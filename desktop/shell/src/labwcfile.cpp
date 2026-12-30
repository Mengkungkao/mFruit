#include "labwcfile.h"
#include "logging.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

using namespace Qt::StringLiterals;

namespace {

// Where a value is in rc.xml.
struct Found {
    bool readable = true;
    bool hasSection = false;
    QString value;
};

Found find(const QByteArray &rcxml, const QString &section, const QString &key)
{
    Found found;
    QXmlStreamReader reader(rcxml);
    int depth = 0;
    bool inSection = false;
    bool inKey = false;
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement()) {
            ++depth;
            if (depth == 2 && reader.name() == section && !found.hasSection) {
                found.hasSection = inSection = true;
                if (reader.attributes().hasAttribute(key))
                    found.value = reader.attributes().value(key).toString().trimmed();
            } else if (depth == 3 && inSection && reader.name() == key) {
                inKey = true;
                found.value.clear();
            }
        } else if (reader.isEndElement()) {
            if (depth == 3)
                inKey = false;
            if (depth == 2)
                inSection = false;
            --depth;
        } else if (reader.isCharacters() && inKey) {
            found.value += reader.text().toString().trimmed();
        }
    }
    found.readable = !reader.hasError();
    return found;
}

} // namespace

QString LabwcFile::path(const QString &name)
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/labwc/"_s + name;
}

std::optional<QString> LabwcFile::value(const QByteArray &rcxml, const QString &section, const QString &key)
{
    if (rcxml.isNull())
        return QString();
    const Found found = find(rcxml, section, key);
    return found.readable ? std::optional(found.value) : std::nullopt;
}

std::optional<QByteArray> LabwcFile::withValue(const QByteArray &rcxml, const QString &section, const QString &key,
                                               const QString &value)
{
    if (rcxml.isNull()) {
        return u"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
               "<!-- Written by the mFruit OS shell for what is chosen in Settings. Settings added here\n"
               "     win over the mFruit OS ones in /etc/xdg/labwc/rc.xml. -->\n"
               "<labwc_config>\n"
               "  <%1>\n"
               "    <%2>%3</%2>\n"
               "  </%1>\n"
               "</labwc_config>\n"_s.arg(section, key, value.toHtmlEscaped())
            .toUtf8();
    }

    const Found found = find(rcxml, section, key);
    if (!found.readable)
        return std::nullopt;
    if (found.value == value)
        return rcxml;
    const bool hasSection = found.hasSection;

    // Then a copy with the value set, token by token, so comments and the
    // rest stay.
    QByteArray out;
    QXmlStreamReader reader(rcxml);
    QXmlStreamWriter writer(&out);
    int depth = 0;
    bool inSection = false;
    bool sectionHasKey = false;
    bool skipping = false;
    bool sectionDone = false;
    while (!reader.atEnd()) {
        reader.readNext();
        switch (reader.tokenType()) {
        case QXmlStreamReader::StartDocument:
            writer.writeStartDocument(reader.documentVersion().toString().isEmpty()
                                          ? u"1.0"_s
                                          : reader.documentVersion().toString());
            // The reader drops the line breaks outside the root: put them
            // back after each thing there.
            writer.writeCharacters(u"\n"_s);
            break;
        case QXmlStreamReader::StartElement: {
            ++depth;
            if (skipping)
                break;
            writer.writeStartElement(reader.qualifiedName().toString());
            QXmlStreamAttributes attributes = reader.attributes();
            const bool theSection = depth == 2 && reader.name() == section && !sectionDone;
            for (const QXmlStreamAttribute &a : std::as_const(attributes)) {
                if (theSection && a.name() == key)
                    writer.writeAttribute(a.qualifiedName().toString(), value);
                else
                    writer.writeAttribute(a.qualifiedName().toString(), a.value().toString());
            }
            if (depth == 1 && !hasSection) {
                writer.writeCharacters(u"\n  "_s);
                writer.writeStartElement(section);
                writer.writeCharacters(u"\n    "_s);
                writer.writeTextElement(key, value);
                writer.writeCharacters(u"\n  "_s);
                writer.writeEndElement();
                sectionDone = true;
            } else if (theSection) {
                inSection = true;
                sectionHasKey = attributes.hasAttribute(key);
            } else if (depth == 3 && inSection && reader.name() == key) {
                writer.writeCharacters(value);
                sectionHasKey = true;
                skipping = true;
            }
            break;
        }
        case QXmlStreamReader::EndElement:
            if (skipping && depth == 3) {
                skipping = false;
                writer.writeEndElement();
            } else if (!skipping) {
                if (depth == 2 && inSection) {
                    if (!sectionHasKey) {
                        writer.writeStartElement(key);
                        writer.writeCharacters(value);
                        writer.writeEndElement();
                    }
                    inSection = false;
                    sectionDone = true;
                }
                writer.writeEndElement();
            }
            --depth;
            break;
        case QXmlStreamReader::Characters:
            if (!skipping) {
                if (reader.isCDATA())
                    writer.writeCDATA(reader.text().toString());
                else
                    writer.writeCharacters(reader.text().toString());
            }
            break;
        case QXmlStreamReader::Comment:
            if (!skipping)
                writer.writeComment(reader.text().toString());
            if (depth == 0)
                writer.writeCharacters(u"\n"_s);
            break;
        case QXmlStreamReader::ProcessingInstruction:
            writer.writeProcessingInstruction(reader.processingInstructionTarget().toString(),
                                              reader.processingInstructionData().toString());
            if (depth == 0)
                writer.writeCharacters(u"\n"_s);
            break;
        case QXmlStreamReader::DTD:
            writer.writeDTD(reader.text().toString());
            writer.writeCharacters(u"\n"_s);
            break;
        case QXmlStreamReader::EntityReference:
            writer.writeEntityReference(reader.name().toString());
            break;
        case QXmlStreamReader::EndDocument:
            writer.writeEndDocument();
            break;
        default:
            break;
        }
    }
    if (!out.endsWith('\n'))
        out.append('\n');
    return out;
}

QString LabwcFile::variable(const QByteArray &environment, const QByteArray &name)
{
    QString found;
    // The last one wins, as in labwc.
    for (const QByteArray &line : environment.split('\n')) {
        if (line.trimmed().startsWith(name + '='))
            found = QString::fromUtf8(line.trimmed().sliced(name.size() + 1)).trimmed();
    }
    return found;
}

QByteArray LabwcFile::withVariable(const QByteArray &environment, const QByteArray &name, const QByteArray &value)
{
    QByteArrayList lines = environment.split('\n');
    bool set = false;
    for (QByteArray &line : lines) {
        if (line.trimmed().startsWith(name + '=')) {
            line = name + '=' + value;
            set = true;
        }
    }
    if (set)
        return lines.join('\n');
    QByteArray out = environment;
    if (!out.isEmpty() && !out.endsWith('\n'))
        out += '\n';
    return out + name + '=' + value + '\n';
}

std::optional<QByteArray> LabwcFile::read(const QString &path)
{
    QFile file(path);
    if (!file.exists())
        return QByteArray();
    if (!file.open(QIODevice::ReadOnly)) {
        qCWarning(lcControl) << "cannot read" << path << "-" << file.errorString();
        return std::nullopt;
    }
    const QByteArray text = file.readAll();
    return text.trimmed().isEmpty() ? QByteArray() : text;
}

bool LabwcFile::write(const QString &path, const QByteArray &text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile out(path);
    if (out.open(QIODevice::WriteOnly) && out.write(text) == text.size() && out.commit())
        return true;
    qCWarning(lcControl) << "cannot write" << path << "-" << out.errorString();
    return false;
}
