// GLib's headers first: they use "signals" as a name, which Qt's headers make
// a keyword.
#include <gio/gio.h>

#include "appearance.h"
#include "logging.h"
#include "sessioncontrol.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <csignal>

using namespace Qt::StringLiterals;

namespace {

const char *schemaId = "org.gnome.desktop.interface";
const QString lightTheme = u"mFruit"_s;
const QString darkTheme = u"mFruit-Dark"_s;

GSettings *gsettings(void *settings)
{
    return static_cast<GSettings *>(settings);
}

QString getString(void *settings, const char *key)
{
    gchar *value = g_settings_get_string(gsettings(settings), key);
    const QString out = QString::fromUtf8(value);
    g_free(value);
    return out;
}

void onChanged(GSettings *, gchar *key, gpointer self)
{
    const QByteArray name(key);
    if (name == "color-scheme" || name == "gtk-theme")
        static_cast<Appearance *>(self)->read();
}

bool ours(const QString &theme)
{
    return theme == lightTheme || theme == darkTheme;
}

} // namespace

Appearance::Appearance(QObject *parent)
    : QObject(parent)
{
    // GSettings aborts on a schema it does not have: look first.
    GSettingsSchemaSource *source = g_settings_schema_source_get_default();
    GSettingsSchema *schema = source ? g_settings_schema_source_lookup(source, schemaId, TRUE) : nullptr;
    const bool usable = schema && g_settings_schema_has_key(schema, "color-scheme")
                        && g_settings_schema_has_key(schema, "gtk-theme");
    if (schema)
        g_settings_schema_unref(schema);
    if (!usable) {
        qCWarning(lcControl) << "no GSettings schema" << schemaId
                             << "(gsettings-desktop-schemas): Dark Mode reaches the shell only";
        return;
    }
    GSettings *settings = g_settings_new(schemaId);
    g_signal_connect(settings, "changed", G_CALLBACK(onChanged), this);
    m_settings = settings;
    read();
}

Appearance::~Appearance()
{
    if (m_settings) {
        g_signal_handlers_disconnect_by_data(gsettings(m_settings), this);
        g_object_unref(gsettings(m_settings));
    }
}

bool Appearance::isDark(const QString &colorScheme, const QString &gtkTheme)
{
    return colorScheme == u"prefer-dark"_s || gtkTheme == darkTheme;
}

QString Appearance::gtkThemeFor(const QString &current, bool dark)
{
    if (!current.isEmpty() && !ours(current))
        return current;
    return dark ? darkTheme : lightTheme;
}

void Appearance::read()
{
    if (!m_settings)
        return;
    const bool dark = isDark(getString(m_settings, "color-scheme"), getString(m_settings, "gtk-theme"));
    if (dark == m_dark)
        return;
    m_dark = dark;
    qCDebug(lcControl) << "appearance:" << (dark ? "dark" : "light");
    Q_EMIT darkChanged();
}

void Appearance::setDark(bool dark)
{
    qCDebug(lcControl) << "control centre: dark mode" << (dark ? "on" : "off");
    if (m_settings) {
        GSettings *settings = gsettings(m_settings);
        g_settings_set_string(settings, "color-scheme", dark ? "prefer-dark" : "default");
        const QString current = getString(m_settings, "gtk-theme");
        const QString theme = gtkThemeFor(current, dark);
        if (theme != current)
            g_settings_set_string(settings, "gtk-theme", theme.toUtf8().constData());
        // The values reach dconf, and so other apps, once GLib's loop runs:
        // read() follows from the changed signal.
        read();
    } else if (dark != m_dark) {
        m_dark = dark;
        qCDebug(lcControl) << "appearance:" << (dark ? "dark" : "light");
        Q_EMIT darkChanged();
    }
    writeLabwcTheme(dark);
}

QString Appearance::labwcConfigPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/labwc/rc.xml"_s;
}

std::optional<QByteArray> Appearance::withLabwcTheme(const QByteArray &rcxml, const QString &theme)
{
    if (rcxml.isNull()) {
        return u"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
               "<!-- Written by the mFruit OS shell for Control Centre's Dark Mode. Settings added here\n"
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

void Appearance::writeLabwcTheme(bool dark)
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
    const QString theme = dark ? darkTheme : lightTheme;
    const std::optional<QByteArray> next = withLabwcTheme(current, theme);
    if (!next) {
        qCDebug(lcControl) << "appearance: leaving" << path << "as it is: it names another theme or is not XML";
        return;
    }
    if (*next != current || current.isNull()) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QSaveFile out(path);
        if (!out.open(QIODevice::WriteOnly) || out.write(*next) != next->size() || !out.commit()) {
            qCWarning(lcControl) << "cannot write" << path << "-" << out.errorString();
            return;
        }
        qCDebug(lcControl) << "appearance: labwc theme" << theme << "in" << path;
    }
    // labwc reads its settings again.
    SessionControl::signalCompositor(SIGHUP);
}
