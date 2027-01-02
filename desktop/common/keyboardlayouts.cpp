#include "keyboardlayouts.h"
#include "searchtext.h"

#include <QCollator>
#include <QFile>

#include <xkbcommon/xkbcommon.h>

using namespace Qt::StringLiterals;

KeyboardLayouts::KeyboardLayouts(QObject *parent)
    : QObject(parent)
    , m_file(u"/usr/share/X11/xkb/rules/evdev.lst"_s)
{
}

void KeyboardLayouts::setFile(const QString &path)
{
    m_file = path;
    m_read = false;
}

// Sections that start with "! name". In "layout" a line is "  au   English
// (Australian)", in "variant" it is "  dvorak   us: English (Dvorak)".
void KeyboardLayouts::read() const
{
    if (m_read)
        return;
    m_read = true;
    m_layouts.clear();
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    QString section;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.startsWith(u'!')) {
            section = line.sliced(1).trimmed();
            continue;
        }
        const qsizetype space = line.indexOf(u' ');
        if (space < 0)
            continue;
        QString id = line.first(space);
        QString name = line.sliced(space).trimmed();
        if (section == u"variant"_s) {
            const qsizetype colon = name.indexOf(u':');
            if (colon < 0)
                continue;
            id = name.first(colon) + u'+' + id;
            name = name.sliced(colon + 1).trimmed();
        } else if (section != u"layout"_s || id == u"custom"_s) {
            // "custom" is an empty place for a layout of one's own.
            continue;
        }
        m_layouts.append({id, name, SearchText::words(name + u' ' + id)});
    }
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(m_layouts.begin(), m_layouts.end(), [&collator](const Layout &a, const Layout &b) {
        const int order = collator.compare(a.name, b.name);
        return order ? order < 0 : a.id < b.id;
    });
}

QString KeyboardLayouts::name(const QString &layout) const
{
    read();
    for (const Layout &known : std::as_const(m_layouts)) {
        if (known.id == layout)
            return known.name;
    }
    return layout;
}

QVariantList KeyboardLayouts::matching(const QString &query) const
{
    read();
    const QStringList words = SearchText::words(query);
    QVariantList out;
    for (const Layout &layout : std::as_const(m_layouts)) {
        const bool matches = std::all_of(words.cbegin(), words.cend(), [&layout](const QString &word) {
            return std::any_of(layout.words.cbegin(), layout.words.cend(),
                               [&word](const QString &w) { return w.startsWith(word); });
        });
        if (matches)
            out.append(QVariantMap{{u"id"_s, layout.id}, {u"name"_s, layout.name}});
    }
    return out;
}

bool KeyboardLayouts::typesLatin(const QString &layout)
{
    const QByteArray name = layout.section(u'+', 0, 0).toUtf8();
    const QByteArray variant = layout.section(u'+', 1).toUtf8();
    if (name.isEmpty())
        return false;
    xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    if (!context)
        return false;
    // What it does not know is no layout, and not worth a line in the log.
    xkb_context_set_log_level(context, XKB_LOG_LEVEL_CRITICAL);
    xkb_rule_names names{};
    names.rules = "evdev";
    names.model = "pc105";
    names.layout = name.constData();
    names.variant = variant.constData();
    names.options = "";
    bool latin = false;
    if (xkb_keymap *keymap = xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS)) {
        QSet<xkb_keysym_t> found;
        for (xkb_keycode_t key = xkb_keymap_min_keycode(keymap); key <= xkb_keymap_max_keycode(keymap); ++key) {
            const xkb_keysym_t *symbols = nullptr;
            // Without Shift or any other key held.
            const int count = xkb_keymap_key_get_syms_by_level(keymap, key, 0, 0, &symbols);
            for (int i = 0; i < count; ++i) {
                if (symbols[i] >= XKB_KEY_a && symbols[i] <= XKB_KEY_z)
                    found.insert(symbols[i]);
            }
        }
        latin = found.size() == 26;
        xkb_keymap_unref(keymap);
    }
    xkb_context_unref(context);
    return latin;
}
