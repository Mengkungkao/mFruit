#include "appearance.h"
#include "logging.h"
#include "sessioncontrol.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <csignal>

using namespace Qt::StringLiterals;

namespace {

const QString plainTheme = u"mFruit"_s;

// One of mfruitos-desktop-theme's.
bool ours(const QString &theme)
{
    static const QRegularExpression name(u"^mFruit(-[A-Z][a-z]+)?(-Dark)?$"_s);
    return name.match(theme).hasMatch();
}

} // namespace

Appearance::Appearance(QObject *parent)
    : QObject(parent)
{
    if (!m_look.available()) {
        qCWarning(lcControl) << "no GNOME settings (gsettings-desktop-schemas): Dark Mode reaches the shell only";
        return;
    }
    connect(&m_look, &DesktopLook::changed, this, &Appearance::read);
    read();
    // What was chosen while the shell did not run.
    applyThemes();
}

QString Appearance::themeName(const QString &accent, bool dark)
{
    QString name = plainTheme;
    if (!accent.isEmpty() && accent != u"orange"_s)
        name += u'-' + accent.at(0).toUpper() + accent.mid(1);
    return dark ? name + u"-Dark"_s : name;
}

QString Appearance::gtkThemeFor(const QString &current, const QString &theme)
{
    return current.isEmpty() || ours(current) ? theme : current;
}

void Appearance::read()
{
    const bool dark = m_look.dark();
    const QString accent = m_look.accent().isEmpty() ? u"orange"_s : m_look.accent();
    const QUrl wallpaper = m_look.wallpaper(dark);
    const bool ownPicture = !wallpaper.isEmpty() && m_look.wallpaper(!dark) == wallpaper;
    const bool darkChange = dark != m_dark;
    const bool accentChange = accent != m_accent;
    const bool wallpaperChange = wallpaper != m_wallpaper || ownPicture != m_ownPicture;
    // All of them before any is announced.
    m_dark = dark;
    m_accent = accent;
    m_wallpaper = wallpaper;
    m_ownPicture = ownPicture;
    if (darkChange) {
        qCDebug(lcControl) << "appearance:" << (dark ? "dark" : "light");
        Q_EMIT darkChanged();
    }
    if (accentChange) {
        qCDebug(lcControl).noquote() << "appearance: accent" << accent;
        Q_EMIT accentChanged();
    }
    if (wallpaperChange) {
        qCDebug(lcControl).noquote() << "appearance: wallpaper"
                                     << (wallpaper.isEmpty() ? u"none"_s : wallpaper.toLocalFile());
        Q_EMIT wallpaperChanged();
    }
    if (darkChange || accentChange)
        applyThemes();
}

void Appearance::setDark(bool dark)
{
    qCDebug(lcControl) << "control centre: dark mode" << (dark ? "on" : "off");
    if (m_look.available()) {
        // read() follows from what GSettings announces.
        m_look.setDark(dark);
    } else if (dark != m_dark) {
        m_dark = dark;
        qCDebug(lcControl) << "appearance:" << (dark ? "dark" : "light");
        Q_EMIT darkChanged();
        applyThemes();
    }
}

void Appearance::applyThemes()
{
    const QString theme = themeName(m_accent, m_dark);
    if (m_look.available()) {
        const QString current = m_look.gtkTheme();
        if (const QString next = gtkThemeFor(current, theme); next != current)
            m_look.setGtkTheme(next);
    }
    writeLabwcTheme(theme);
}

QString Appearance::labwcConfigPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/labwc/rc.xml"_s;
}

std::optional<QByteArray> Appearance::withLabwcTheme(const QByteArray &rcxml, const QString &theme)
{
    if (rcxml.isNull()) {
        return u"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
               "<!-- Written by the mFruit OS shell for Dark Mode and the accent colour. Settings added here\n"
               "     win over the mFruit OS ones in /etc/xdg/labwc/rc.xml. -->\n"
               "<labwc_config>\n"
               "  <theme>\n"
               "    <name>%1</name>\n"
               "  </theme>\n"
               "</labwc_config>\n"_s.arg(theme)
            .toUtf8();
    }

    // First the theme the file names now, and whether it reads at all.
    QString named;
    bool hasTheme = false;
    {
        QXmlStreamReader reader(rcxml);
        int depth = 0;
        bool inTheme = false;
        bool inName = false;
        while (!reader.atEnd()) {
            reader.readNext();
            if (reader.isStartElement()) {
                ++depth;
                if (depth == 2 && reader.name() == u"theme"_s && !hasTheme) {
                    hasTheme = inTheme = true;
                    if (reader.attributes().hasAttribute(u"name"_s))
                        named = reader.attributes().value(u"name"_s).toString().trimmed();
                } else if (depth == 3 && inTheme && reader.name() == u"name"_s) {
                    inName = true;
                    named.clear();
                }
            } else if (reader.isEndElement()) {
                if (depth == 3)
                    inName = false;
                if (depth == 2)
                    inTheme = false;
                --depth;
            } else if (reader.isCharacters() && inName) {
                named += reader.text().toString().trimmed();
            }
        }
        if (reader.hasError())
            return std::nullopt;
    }
    if (!named.isEmpty() && !ours(named))
        return std::nullopt;
    if (named == theme)
        return rcxml;

    // Then a copy with the name set, token by token, so comments and the
    // rest stay.
    QByteArray out;
    QXmlStreamReader reader(rcxml);
    QXmlStreamWriter writer(&out);
    int depth = 0;
    bool inTheme = false;
    bool themeHasName = false;
    bool skipping = false;
    bool themeDone = false;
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
            const bool theTheme = depth == 2 && reader.name() == u"theme"_s && !themeDone;
            for (const QXmlStreamAttribute &a : std::as_const(attributes)) {
                if (theTheme && a.name() == u"name"_s)
                    writer.writeAttribute(a.qualifiedName().toString(), theme);
                else
                    writer.writeAttribute(a.qualifiedName().toString(), a.value().toString());
            }
            if (depth == 1 && !hasTheme) {
                writer.writeCharacters(u"\n  "_s);
                writer.writeStartElement(u"theme"_s);
                writer.writeCharacters(u"\n    "_s);
                writer.writeTextElement(u"name"_s, theme);
                writer.writeCharacters(u"\n  "_s);
                writer.writeEndElement();
                themeDone = true;
            } else if (theTheme) {
                inTheme = true;
                themeHasName = attributes.hasAttribute(u"name"_s);
            } else if (depth == 3 && inTheme && reader.name() == u"name"_s) {
                writer.writeCharacters(theme);
                themeHasName = true;
                skipping = true;
            }
            break;
        }
        case QXmlStreamReader::EndElement:
            if (skipping && depth == 3) {
                skipping = false;
                writer.writeEndElement();
            } else if (!skipping) {
                if (depth == 2 && inTheme) {
                    if (!themeHasName) {
                        writer.writeStartElement(u"name"_s);
                        writer.writeCharacters(theme);
                        writer.writeEndElement();
                    }
                    inTheme = false;
                    themeDone = true;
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

void Appearance::writeLabwcTheme(const QString &theme)
{
    const QString path = labwcConfigPath();
    QByteArray current;
    QFile file(path);
    if (file.exists()) {
        if (!file.open(QIODevice::ReadOnly)) {
            qCWarning(lcControl) << "cannot read" << path << "-" << file.errorString();
            return;
        }
        current = file.readAll();
        file.close();
    }
    // An empty file is as good as none.
    if (current.trimmed().isEmpty())
        current = QByteArray();
    // With no file, labwc has the session's own (/etc/xdg/labwc/rc.xml), which
    // names the plain theme.
    if (current.isNull() && theme == plainTheme)
        return;
    const std::optional<QByteArray> next = withLabwcTheme(current, theme);
    if (!next) {
        qCDebug(lcControl) << "appearance: leaving" << path << "as it is: it names another theme or is not XML";
        return;
    }
    if (*next == current)
        return;
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly) || out.write(*next) != next->size() || !out.commit()) {
        qCWarning(lcControl) << "cannot write" << path << "-" << out.errorString();
        return;
    }
    qCDebug(lcControl) << "appearance: labwc theme" << theme << "in" << path;
    // labwc reads its settings again.
    SessionControl::signalCompositor(SIGHUP);
}
