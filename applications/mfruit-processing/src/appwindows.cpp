#include "appwindows.h"

using namespace Qt::StringLiterals;

namespace {

// Whether a window that calls itself so is one of the app's: apps use the
// desktop file's name, the last part of it, or what the file says.
bool isOf(const QString &window, const QString &id, const AppInfo *app)
{
    const QString name = id.endsWith(".desktop"_L1) ? id.chopped(8) : id;
    const auto same = [&window](const QString &other) {
        return !other.isEmpty() && window.compare(other, Qt::CaseInsensitive) == 0;
    };
    return same(name) || same(name.section(u'.', -1)) || (app != nullptr && same(app->windowClass));
}

} // namespace

QList<int> AppWindows::of(const QString &id, const QList<OpenWindow> &windows, const Directory &directory)
{
    QList<int> found;
    if (id.isEmpty())
        return found;
    const AppInfo *app = directory.app({id});
    // The app that runs in the terminal with this window, if any.
    const auto inTerminal = [&directory](const OpenWindow &window) -> const AppInfo * {
        for (const AppInfo &other : directory.apps) {
            if (other.terminal && !other.name.isEmpty() && other.name == window.title
                && !isOf(window.appId, other.id, &other))
                return &other;
        }
        return nullptr;
    };
    for (const OpenWindow &window : windows) {
        if (window.appId.isEmpty())
            continue;
        const AppInfo *guest = inTerminal(window);
        if (guest != nullptr ? guest->id == id : isOf(window.appId, id, app))
            found << window.id;
    }
    return found;
}
