#include "apps.h"
#include "logging.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace {

// Programs that start other programs: an app's window is not named after
// them, so they say nothing about which app a window belongs to.
const QStringList launcherPrograms = {
    u"env"_s, u"sh"_s, u"bash"_s, u"python"_s, u"python3"_s, u"flatpak"_s, u"sudo"_s,
    u"pkexec"_s, u"gtk-launch"_s, u"systemd-run"_s, u"x-terminal-emulator"_s,
};

QString withoutSuffix(const QString &id)
{
    return id.endsWith(u".desktop"_s) ? id.chopped(8) : id;
}

} // namespace

Apps::Apps(QObject *parent)
    : QObject(parent)
{
    m_desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(u':', Qt::SkipEmptyParts);
    m_rescan.setSingleShot(true);
    m_rescan.setInterval(300);
    connect(&m_rescan, &QTimer::timeout, this, [this] {
        scan();
        Q_EMIT changed();
    });
    // A folder changed: wait for the rest of an install before reading.
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_rescan, qOverload<>(&QTimer::start));
    scan();
}

Apps *Apps::instance()
{
    static Apps *apps = new Apps(QCoreApplication::instance());
    return apps;
}

Apps *Apps::create(QQmlEngine *, QJSEngine *)
{
    Apps *apps = instance();
    QJSEngine::setObjectOwnership(apps, QJSEngine::CppOwnership);
    return apps;
}

QStringList Apps::systemLocales()
{
    // LC_ALL, then LC_MESSAGES, then LANG, as the specification says:
    // lang_COUNTRY@MODIFIER, lang_COUNTRY, lang@MODIFIER, lang.
    QString value = qEnvironmentVariable("LC_ALL");
    if (value.isEmpty())
        value = qEnvironmentVariable("LC_MESSAGES");
    if (value.isEmpty())
        value = qEnvironmentVariable("LANG");
    QString modifier;
    if (const qsizetype at = value.indexOf(u'@'); at >= 0) {
        modifier = value.mid(at + 1);
        value.truncate(at);
    }
    if (const qsizetype dot = value.indexOf(u'.'); dot >= 0)
        value.truncate(dot);
    if (value.isEmpty() || value == u"C"_s || value == u"POSIX"_s)
        return {};
    const QString lang = value.section(u'_', 0, 0);
    const QString country = value.contains(u'_') ? value.section(u'_', 1) : QString();
    QStringList locales;
    if (!country.isEmpty() && !modifier.isEmpty())
        locales << lang + u'_' + country + u'@' + modifier;
    if (!country.isEmpty())
        locales << lang + u'_' + country;
    if (!modifier.isEmpty())
        locales << lang + u'@' + modifier;
    locales << lang;
    return locales;
}

QString Apps::unescape(const QString &value)
{
    QString out;
    out.reserve(value.size());
    for (qsizetype i = 0; i < value.size(); ++i) {
        const QChar c = value.at(i);
        if (c != u'\\' || i + 1 == value.size()) {
            out += c;
            continue;
        }
        const QChar next = value.at(++i);
        switch (next.unicode()) {
        case 's': out += u' '; break;
        case 'n': out += u'\n'; break;
        case 't': out += u'\t'; break;
        case 'r': out += u'\r'; break;
        case '\\': out += u'\\'; break;
        default:
            out += c;
            out += next;
        }
    }
    return out;
}

QStringList Apps::splitList(const QString &value)
{
    QStringList items;
    QString item;
    for (qsizetype i = 0; i < value.size(); ++i) {
        const QChar c = value.at(i);
        if (c == u'\\' && i + 1 < value.size() && value.at(i + 1) == u';') {
            item += u';';
            ++i;
        } else if (c == u';') {
            items << unescape(item);
            item.clear();
        } else {
            item += c;
        }
    }
    if (!item.isEmpty())
        items << unescape(item);
    items.removeAll(QString());
    return items;
}

DesktopEntry Apps::parse(const QString &path, const QString &id, const QByteArray &contents,
                         const QStringList &locales)
{
    DesktopEntry entry;
    entry.id = id;
    entry.path = path;
    // For the keys that have translations, the rank of the value kept:
    // 0 for the best locale, locales.size() for the untranslated value.
    QHash<QString, qsizetype> rank;
    auto keep = [&](const QString &key, const QString &locale, auto &&apply) {
        const qsizetype r = locale.isEmpty() ? locales.size() : locales.indexOf(locale);
        if (r < 0)
            return;
        if (const auto it = rank.constFind(key); it != rank.cend() && *it <= r)
            return;
        rank.insert(key, r);
        apply();
    };

    bool inEntry = false;
    const QStringList lines = QString::fromUtf8(contents).split(u'\n');
    for (QString line : lines) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith(u'#'))
            continue;
        if (line.startsWith(u'[')) {
            inEntry = line == u"[Desktop Entry]"_s;
            continue;
        }
        if (!inEntry)
            continue;
        const qsizetype eq = line.indexOf(u'=');
        if (eq <= 0)
            continue;
        QString key = line.left(eq).trimmed();
        const QString value = line.mid(eq + 1).trimmed();
        QString locale;
        if (const qsizetype open = key.indexOf(u'['); open > 0 && key.endsWith(u']')) {
            locale = key.mid(open + 1, key.size() - open - 2);
            key.truncate(open);
        }
        if (key == u"Name"_s)
            keep(key, locale, [&] { entry.name = unescape(value); });
        else if (key == u"GenericName"_s)
            keep(key, locale, [&] { entry.genericName = unescape(value); });
        else if (key == u"Comment"_s)
            keep(key, locale, [&] { entry.comment = unescape(value); });
        else if (key == u"Keywords"_s)
            keep(key, locale, [&] { entry.keywords = splitList(value); });
        else if (!locale.isEmpty())
            continue;
        else if (key == u"Type"_s)
            entry.application = value == u"Application"_s;
        else if (key == u"Icon"_s)
            entry.icon = unescape(value);
        else if (key == u"Exec"_s)
            entry.exec = unescape(value);
        else if (key == u"TryExec"_s)
            entry.tryExec = unescape(value);
        else if (key == u"Path"_s)
            entry.workingDirectory = unescape(value);
        else if (key == u"StartupWMClass"_s)
            entry.startupWMClass = unescape(value);
        else if (key == u"Categories"_s)
            entry.categories = splitList(value);
        else if (key == u"OnlyShowIn"_s)
            entry.onlyShowIn = splitList(value);
        else if (key == u"NotShowIn"_s)
            entry.notShowIn = splitList(value);
        else if (key == u"Terminal"_s)
            entry.terminal = value == u"true"_s;
        else if (key == u"NoDisplay"_s)
            entry.noDisplay = value == u"true"_s;
        else if (key == u"Hidden"_s)
            entry.hidden = value == u"true"_s;
        else if (key == u"X-GNOME-Autostart-enabled"_s)
            entry.opensAtLogin = value != u"false"_s;
        else if (key == u"X-mFruit-Added"_s)
            entry.added = value == u"true"_s;
        else if (key == u"X-mFruit-Choice"_s)
            entry.choice = unescape(value);
    }
    return entry;
}

QStringList Apps::execArguments(const DesktopEntry &entry)
{
    // Split Exec into arguments: spaces separate them outside double quotes;
    // inside, a backslash keeps the next character as it is.
    QStringList words;
    QString word;
    bool quoted = false;
    bool inWord = false;
    const QString &exec = entry.exec;
    for (qsizetype i = 0; i < exec.size(); ++i) {
        const QChar c = exec.at(i);
        if (quoted) {
            if (c == u'\\' && i + 1 < exec.size()) {
                word += exec.at(++i);
            } else if (c == u'"') {
                quoted = false;
            } else {
                word += c;
            }
        } else if (c == u'"') {
            quoted = true;
            inWord = true;
        } else if (c.isSpace()) {
            if (inWord)
                words << word;
            word.clear();
            inWord = false;
        } else {
            word += c;
            inWord = true;
        }
    }
    if (inWord)
        words << word;

    // The field codes, for an app started without files or URLs.
    static const QStringList dropped = {
        u"%f"_s, u"%F"_s, u"%u"_s, u"%U"_s, u"%d"_s, u"%D"_s, u"%n"_s, u"%N"_s, u"%v"_s, u"%m"_s,
    };
    QStringList args;
    for (const QString &w : std::as_const(words)) {
        if (dropped.contains(w))
            continue;
        if (w == u"%i"_s) {
            if (!entry.icon.isEmpty())
                args << u"--icon"_s << entry.icon;
            continue;
        }
        QString out;
        for (qsizetype i = 0; i < w.size(); ++i) {
            if (w.at(i) != u'%' || i + 1 == w.size()) {
                out += w.at(i);
                continue;
            }
            switch (w.at(++i).unicode()) {
            case '%': out += u'%'; break;
            case 'c': out += entry.name; break;
            case 'k': out += entry.path; break;
            default: break; // a field code with no value here
            }
        }
        args << out;
    }
    return args;
}

bool Apps::showsIn(const DesktopEntry &entry, const QStringList &desktops)
{
    auto any = [&](const QStringList &list) {
        for (const QString &d : desktops)
            if (list.contains(d))
                return true;
        return false;
    };
    if (!entry.onlyShowIn.isEmpty() && !any(entry.onlyShowIn))
        return false;
    return !any(entry.notShowIn);
}

QString Apps::escapeUnitName(const QString &text)
{
    // As systemd-escape does: what is not a letter, a digit, ':', '_' or a
    // '.' that does not lead becomes \xNN.
    QString out;
    const QByteArray bytes = text.toUtf8();
    for (qsizetype i = 0; i < bytes.size(); ++i) {
        const char c = bytes.at(i);
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
                           || c == ':' || c == '_' || (c == '.' && i > 0);
        if (plain)
            out += QLatin1Char(c);
        else
            out += u"\\x"_s + QString::number(uchar(c), 16).rightJustified(2, u'0');
    }
    return out;
}

QStringList Apps::scopeCommand(const QString &id, const QString &random)
{
    // A systemd user manager runs (as in the mFruit OS session): the app gets
    // a scope of its own, as the XDG convention for app units names it, so
    // stopping the shell's service does not stop the app.
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (runtime.isEmpty() || !QFileInfo::exists(runtime + u"/systemd/private"_s)
        || QStandardPaths::findExecutable(u"systemd-run"_s).isEmpty())
        return {};
    return {
        u"systemd-run"_s, u"--user"_s, u"--scope"_s, u"--quiet"_s, u"--collect"_s,
        u"--slice=app.slice"_s,
        u"--unit=app-mfruit-"_s + escapeUnitName(withoutSuffix(id)) + u'-' + random + u".scope"_s,
        u"--"_s,
    };
}

QProcessEnvironment Apps::appEnvironment(const QProcessEnvironment &shell)
{
    QProcessEnvironment env = shell;
    // The shell's service's own folder (StartupApps).
    env.remove(u"RUNTIME_DIRECTORY"_s);
    for (const QString &name : {u"QT_QPA_PLATFORM"_s, u"QT_QPA_PLATFORMTHEME"_s}) {
        const QString saved = u"MFRUIT_SESSION_"_s + name;
        if (!env.contains(saved))
            continue;
        const QString value = env.value(saved);
        env.remove(saved);
        if (value.isEmpty())
            env.remove(name);
        else
            env.insert(name, value);
    }
    return env;
}

static bool isTerminal(const DesktopEntry &entry)
{
    return entry.categories.contains(u"TerminalEmulator"_s);
}

QStringList Apps::launchArguments(const DesktopEntry &entry)
{
    const QStringList argv = execArguments(entry);
    if (argv.isEmpty() || !entry.terminal)
        return argv;
    // Debian's policy has every x-terminal-emulator take -T and -e.
    return QStringList{u"x-terminal-emulator"_s, u"-T"_s, entry.name, u"-e"_s} + argv;
}

// The terminals' colours with another accent: a copy of the file in the
// person's runtime folder, which is empty again after they log out. The file
// itself when it has that accent, or cannot be read or copied.
static QString withAccent(const QString &file, const QColor &accent, const QString &runtime)
{
    QFile in(file);
    if (!accent.isValid() || runtime.isEmpty() || !in.open(QIODevice::ReadOnly))
        return file;
    QByteArray text = in.readAll();
    static const QRegularExpression cursor(u"^\\*cr: *(#[0-9a-f]{6})$"_s, QRegularExpression::MultilineOption);
    const QByteArray own = cursor.match(QString::fromUtf8(text)).captured(1).toUtf8();
    const QByteArray wanted = accent.name().toUtf8();
    if (own.isEmpty() || own == wanted)
        return file;
    text.replace(own, wanted);
    const QDir dir(runtime + u"/mfruitos-shell"_s);
    const QString copy = dir.filePath(QFileInfo(file).completeBaseName() + u'-' + accent.name().mid(1) + u".xresources"_s);
    dir.mkpath(u"."_s);
    QSaveFile out(copy);
    if (!out.open(QIODevice::WriteOnly) || out.write(text) != text.size() || !out.commit()) {
        qCWarning(lcApps) << "cannot write" << copy << "-" << out.errorString();
        return file;
    }
    return copy;
}

QProcessEnvironment Apps::launchEnvironment(const QProcessEnvironment &shell, const DesktopEntry &entry, bool dark,
                                            const QColor &accent)
{
    QProcessEnvironment env = appEnvironment(shell);
    if ((entry.terminal || isTerminal(entry)) && !env.contains(u"XENVIRONMENT"_s)
        && !QFileInfo::exists(env.value(u"HOME"_s, QDir::homePath()) + u"/.Xdefaults"_s)) {
        const QString dir = env.value(u"MFRUIT_SHELL_DIR"_s, u"/usr/share/mfruitos-shell"_s);
        const QString file = dir + (dark ? u"/terminal-dark.xresources"_s : u"/terminal-light.xresources"_s);
        env.insert(u"XENVIRONMENT"_s, withAccent(file, accent, env.value(u"XDG_RUNTIME_DIR"_s)));
        // The terminal asks for them under this name: Processing (htop) has
        // colours of its own in those files.
        const QString program = entry.terminal ? execArguments(entry).value(0) : QString();
        if (!program.isEmpty())
            env.insert(u"RESOURCE_NAME"_s, QFileInfo(program).fileName());
    }
    return env;
}

QString Apps::osApplicationsDir()
{
    const QString dir = qEnvironmentVariable("MFRUIT_OS_APPLICATIONS");
    return dir.isEmpty() ? u"/usr/share/mfruitos/applications"_s : dir;
}

void Apps::scan()
{
    // The person's own folder, then mFruit OS's, then the system's: mFruit OS
    // hides entries that are no use in its desktop (PCManFM's Desktop
    // Preferences, for a desktop it does not draw) with Hidden copies, and
    // the person's own copy still wins.
    m_dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    m_dirs.insert(qMin(1, m_dirs.size()), osApplicationsDir());
    const QStringList locales = systemLocales();
    QHash<QString, DesktopEntry> entries;
    for (const QString &dir : std::as_const(m_dirs)) {
        QDirIterator it(dir, {u"*.desktop"_s}, QDir::Files, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (it.hasNext()) {
            const QString path = it.next();
            // The desktop file ID: the path under applications/, '/' as '-'.
            const QString id = QDir(dir).relativeFilePath(path).replace(u'/', u'-');
            if (entries.contains(id))
                continue; // a folder earlier in the list has it
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly))
                continue;
            entries.insert(id, parse(path, id, file.readAll(), locales));
        }
    }
    // A Hidden entry, or one that is not an app, hides the same ID further
    // down the list: drop it only now.
    entries.removeIf([](const auto &it) { return it.value().hidden || !it.value().application; });
    m_entries = entries;

    // How windows name their app, best guess first: the desktop file ID, the
    // StartupWMClass the file gives, the last part of a reverse-DNS ID, the
    // program's name.
    QHash<QString, std::pair<int, QString>> byAppId;
    auto add = [&](const QString &key, int rank, const DesktopEntry &e) {
        if (key.isEmpty())
            return;
        const QString k = key.toLower();
        rank = rank * 2 + (e.noDisplay ? 1 : 0); // prefer apps that show
        const auto it = byAppId.constFind(k);
        if (it == byAppId.cend() || it->first > rank || (it->first == rank && it->second > e.id))
            byAppId.insert(k, {rank, e.id});
    };
    for (const DesktopEntry &e : std::as_const(m_entries)) {
        if (!installed(e))
            continue;
        const QString base = withoutSuffix(e.id);
        add(base, 0, e);
        add(e.startupWMClass, 1, e);
        if (base.count(u'.') >= 2)
            add(base.section(u'.', -1), 2, e);
        const QStringList args = execArguments(e);
        if (!args.isEmpty()) {
            const QString program = QFileInfo(args.first()).fileName();
            if (!launcherPrograms.contains(program))
                add(program, 3, e);
        }
    }
    m_byAppId.clear();
    for (auto it = byAppId.cbegin(); it != byAppId.cend(); ++it)
        m_byAppId.insert(it.key(), it->second);

    ++m_revision;
    qCDebug(lcApps) << "apps:" << m_entries.size() << "desktop files in" << m_dirs;
    watch();
}

void Apps::watch()
{
    QStringList dirs;
    for (const QString &dir : std::as_const(m_dirs)) {
        if (!QFileInfo(dir).isDir())
            continue;
        dirs << dir;
        QDirIterator it(dir, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext())
            dirs << it.next();
    }
    const QStringList old = m_watcher.directories();
    for (const QString &d : old)
        if (!dirs.contains(d))
            m_watcher.removePath(d);
    for (const QString &d : std::as_const(dirs))
        if (!old.contains(d))
            m_watcher.addPath(d);
}

bool Apps::installed(const DesktopEntry &entry) const
{
    if (entry.tryExec.isEmpty())
        return true;
    if (QDir::isAbsolutePath(entry.tryExec))
        return QFileInfo(entry.tryExec).isExecutable();
    return !QStandardPaths::findExecutable(entry.tryExec).isEmpty();
}

const DesktopEntry *Apps::find(const QString &id) const
{
    const auto it = m_entries.constFind(id);
    if (it == m_entries.cend() || !installed(*it) || !showsIn(*it, m_desktops))
        return nullptr;
    return &*it;
}

QString Apps::idForAppId(const QString &appId) const
{
    if (appId.isEmpty())
        return {};
    if (find(appId + u".desktop"_s))
        return appId + u".desktop"_s;
    // An app in mFruit OS's own format (platform/apps) that is a web page in a
    // Chromium window: Chromium names it after the page's file, which is in
    // the person's home and in the folder of the app's version, so that its
    // desktop file cannot say it.
    static const QRegularExpression own(u"^chrome-_.*_mfruitos_apps_(.+?)_versions_"_s);
    if (const QRegularExpressionMatch match = own.match(appId); match.hasMatch()) {
        if (const QString id = match.captured(1) + u".desktop"_s; find(id))
            return id;
    }
    const QString id = m_byAppId.value(appId.toLower());
    return find(id) ? id : QString();
}

QString Apps::appIdInTerminal(const QString &appId, const QString &title) const
{
    if (title.isEmpty())
        return {};
    const DesktopEntry *terminal = find(idForAppId(appId));
    if (!terminal || !isTerminal(*terminal))
        return {};
    QString id;
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        // Two with the same name: always the same one.
        if (it->terminal && it->name == title && find(it.key()) && (id.isEmpty() || it.key() < id))
            id = it.key();
    }
    return withoutSuffix(id);
}

QList<const DesktopEntry *> Apps::shown() const
{
    QList<const DesktopEntry *> list;
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        const DesktopEntry *e = find(it.key());
        if (e && !e->noDisplay)
            list.append(e);
    }
    std::sort(list.begin(), list.end(), [](const DesktopEntry *a, const DesktopEntry *b) {
        const int order = QString::localeAwareCompare(a->name, b->name);
        return order != 0 ? order < 0 : a->id < b->id;
    });
    return list;
}

QVariantMap Apps::entry(const QString &id) const
{
    const DesktopEntry *e = find(id);
    if (!e)
        return {};
    return {
        {u"id"_s, e->id},
        {u"name"_s, e->name},
        {u"genericName"_s, e->genericName},
        {u"comment"_s, e->comment},
        {u"icon"_s, e->icon},
        {u"keywords"_s, e->keywords},
        {u"categories"_s, e->categories},
        {u"noDisplay"_s, e->noDisplay},
    };
}

bool Apps::launch(const QString &id)
{
    const DesktopEntry *e = find(id);
    if (!e) {
        qCWarning(lcApps) << "cannot start" << id << "- no such app";
        return false;
    }
    return start(*e);
}

bool Apps::canStart(const DesktopEntry &entry) const
{
    if (!entry.application || entry.hidden || !installed(entry) || !showsIn(entry, m_desktops))
        return false;
    const QString program = execArguments(entry).value(0);
    return !program.isEmpty() && !QStandardPaths::findExecutable(program).isEmpty();
}

bool Apps::start(const DesktopEntry &entry)
{
    const QString id = entry.id;
    const QStringList argv = launchArguments(entry);
    if (argv.isEmpty()) {
        qCWarning(lcApps) << "cannot start" << id << "- its Exec is empty";
        return false;
    }
    const QString random = QString::number(QRandomGenerator::global()->generate64(), 16);
    const QStringList command = scopeCommand(id, random) + argv;

    QProcess process;
    process.setProgram(command.first());
    process.setArguments(command.mid(1));
    process.setStandardInputFile(QProcess::nullDevice());
    process.setProcessEnvironment(launchEnvironment(QProcessEnvironment::systemEnvironment(), entry, m_dark, m_accent));
    const QString dir = entry.workingDirectory.isEmpty() ? QDir::homePath() : entry.workingDirectory;
    process.setWorkingDirectory(QFileInfo(dir).isDir() ? dir : QDir::homePath());
    qint64 pid = 0;
    QElapsedTimer clock;
    clock.start();
    if (!process.startDetached(&pid)) {
        qCWarning(lcApps) << "cannot start" << id << "-" << process.errorString();
        return false;
    }
    qCInfo(lcApps).noquote() << "started" << id << "as" << command.join(u' ') << "( PID" << pid << ") in"
                             << clock.elapsed() << "ms";
    Q_EMIT launched(id);
    return true;
}
