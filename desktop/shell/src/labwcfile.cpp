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

// The start of a file of the shell's own.
QString newFileStart()
{
    return u"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
           "<!-- Written by the mFruit OS shell for what is chosen in Settings. Settings added here\n"
           "     win over the mFruit OS ones in /etc/xdg/labwc/rc.xml. -->\n"
           "<labwc_config>\n"_s;
}

// Puts something at a line's start, in front of an end tag that has a line to
// itself; closing is the indent of one that has not.
void insertBefore(QString &out, qint64 at, const QString &what, const QString &indent, const QString &closing)
{
    qint64 line = at;
    while (line > 0 && (out.at(line - 1) == u' ' || out.at(line - 1) == u'\t'))
        --line;
    const bool ownLine = line > 0 && out.at(line - 1) == u'\n';
    if (ownLine)
        out.insert(line, indent + what + u'\n');
    else
        out.insert(at, u'\n' + indent + what + u'\n' + closing);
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
        return (newFileStart()
                + u"  <%1>\n"
                  "    <%2>%3</%2>\n"
                  "  </%1>\n"
                  "</labwc_config>\n"_s.arg(section, key, value.toHtmlEscaped()))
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

std::optional<QByteArray> LabwcFile::withDevice(const QByteArray &rcxml, const QString &category,
                                                const QList<std::pair<QString, QString>> &values)
{
    const auto element = [](const std::pair<QString, QString> &value) {
        return u"<%1>%2</%1>"_s.arg(value.first, value.second.toHtmlEscaped());
    };
    QString device = u"<device category=\"%1\">"_s.arg(category.toHtmlEscaped());
    for (const auto &value : values)
        device += u"\n      "_s + element(value);
    device += u"\n    </device>"_s;
    const QString libinput = u"<libinput>\n    "_s + device + u"\n  </libinput>"_s;
    if (rcxml.isNull())
        return (newFileStart() + u"  "_s + libinput + u"\n</labwc_config>\n"_s).toUtf8();

    // Where things are in the text, so that only what changes is touched.
    struct Child {
        QString name;
        qint64 start;
        qint64 end;
    };
    struct Device {
        QList<Child> children;
        // Where its content ends, and the whole of it when it has none.
        qint64 contentEnd = -1;
        qint64 start = -1;
        qint64 end = -1;
        bool selfClosing = false;
    };
    const QString text = QString::fromUtf8(rcxml);
    std::optional<Device> found;
    Device now;
    bool isIt = false;
    bool inLibinput = false;
    // The last <libinput>, and the end of the root's content.
    qint64 libinputStart = -1;
    qint64 libinputContentEnd = -1;
    qint64 libinputEnd = -1;
    bool libinputSelfClosing = false;
    qint64 rootContentEnd = -1;

    QXmlStreamReader reader(text);
    int depth = 0;
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement() && !reader.isEndElement())
            continue;
        const qint64 end = reader.characterOffset();
        // Where the tag starts. Not the offset before it was read: after text
        // the reader has taken the next "<" already.
        const qint64 start = text.lastIndexOf(u'<', end - 1);
        // "<a/>" is a start and an end, and the end takes no room.
        const bool selfClosing = end >= 2 && text.at(end - 2) == u'/';
        if (reader.isStartElement()) {
            ++depth;
            if (depth == 2 && reader.name() == "libinput"_L1) {
                inLibinput = true;
                libinputStart = start;
                libinputSelfClosing = selfClosing;
            } else if (depth == 3 && inLibinput && reader.name() == "device"_L1) {
                now = {};
                now.start = start;
                now.selfClosing = selfClosing;
                isIt = reader.attributes().value("category"_L1).compare(category, Qt::CaseInsensitive) == 0;
            } else if (depth == 4 && isIt) {
                now.children.append({reader.name().toString(), start, end});
            }
        } else if (reader.isEndElement()) {
            if (depth == 4 && isIt) {
                now.children.last().end = end;
            } else if (depth == 3 && isIt) {
                now.contentEnd = start;
                now.end = end;
                found = now;
                isIt = false;
            } else if (depth == 2 && inLibinput) {
                libinputContentEnd = start;
                libinputEnd = end;
                inLibinput = false;
            } else if (depth == 1) {
                // "<labwc_config/>" has nothing in it.
                if (selfClosing)
                    return withDevice(QByteArray(), category, values);
                rootContentEnd = start;
            }
            --depth;
        }
    }
    if (reader.hasError() || rootContentEnd < 0)
        return std::nullopt;

    QString out = text;
    if (found && found->selfClosing) {
        out.replace(found->start, found->end - found->start, device);
    } else if (found) {
        // From the end, so that what is before keeps its place.
        QString missing;
        QList<std::pair<Child, QString>> changes;
        for (const auto &value : values) {
            const auto child = std::find_if(found->children.crbegin(), found->children.crend(), [&value](const Child &c) {
                return c.name.compare(value.first, Qt::CaseInsensitive) == 0;
            });
            if (child == found->children.crend())
                missing += element(value);
            else
                changes.append({*child, element(value)});
        }
        out.insert(found->contentEnd, missing);
        std::sort(changes.begin(), changes.end(),
                  [](const auto &a, const auto &b) { return a.first.start > b.first.start; });
        for (const auto &[child, with] : std::as_const(changes))
            out.replace(child.start, child.end - child.start, with);
    } else if (libinputStart >= 0 && libinputSelfClosing) {
        out.replace(libinputStart, libinputEnd - libinputStart, libinput);
    } else if (libinputStart >= 0) {
        insertBefore(out, libinputContentEnd, device, u"    "_s, u"  "_s);
    } else {
        insertBefore(out, rootContentEnd, libinput, u"  "_s, QString());
    }
    return out.toUtf8();
}

std::optional<QByteArray> LabwcFile::withChild(const QByteArray &rcxml, const QString &section,
                                               const std::function<bool(const QString &, const QString &)> &ours,
                                               const QString &element)
{
    const QString whole = u"<%1>\n    %2\n  </%1>"_s.arg(section, element);
    if (rcxml.isNull())
        return (newFileStart() + u"  "_s + whole + u"\n</labwc_config>\n"_s).toUtf8();

    // Where things are in the text, so that only what changes is touched.
    const QString text = QString::fromUtf8(rcxml);
    bool inSection = false;
    QString childName;
    qint64 childStart = -1;
    qint64 foundStart = -1;
    qint64 foundEnd = -1;
    // The last of that section, and the end of the root's content.
    qint64 sectionStart = -1;
    qint64 sectionContentEnd = -1;
    qint64 sectionEnd = -1;
    bool sectionSelfClosing = false;
    qint64 rootContentEnd = -1;

    QXmlStreamReader reader(text);
    int depth = 0;
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement() && !reader.isEndElement())
            continue;
        // As in withDevice.
        const qint64 end = reader.characterOffset();
        const qint64 start = text.lastIndexOf(u'<', end - 1);
        const bool selfClosing = end >= 2 && text.at(end - 2) == u'/';
        if (reader.isStartElement()) {
            ++depth;
            if (depth == 2 && reader.name() == section) {
                inSection = true;
                sectionStart = start;
                sectionSelfClosing = selfClosing;
            } else if (depth == 3 && inSection) {
                childName = reader.name().toString();
                childStart = start;
            }
        } else {
            if (depth == 3 && inSection && ours(childName, text.sliced(childStart, end - childStart))) {
                foundStart = childStart;
                foundEnd = end;
            } else if (depth == 2 && inSection) {
                sectionContentEnd = start;
                sectionEnd = end;
                inSection = false;
            } else if (depth == 1) {
                // "<labwc_config/>" has nothing in it.
                if (selfClosing)
                    return withChild(QByteArray(), section, ours, element);
                rootContentEnd = start;
            }
            --depth;
        }
    }
    if (reader.hasError() || rootContentEnd < 0)
        return std::nullopt;

    QString out = text;
    if (foundStart >= 0)
        out.replace(foundStart, foundEnd - foundStart, element);
    else if (sectionStart >= 0 && sectionSelfClosing)
        out.replace(sectionStart, sectionEnd - sectionStart, whole);
    else if (sectionStart >= 0)
        insertBefore(out, sectionContentEnd, element, u"    "_s, u"  "_s);
    else
        insertBefore(out, rootContentEnd, whole, u"  "_s, QString());
    return out.toUtf8();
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
