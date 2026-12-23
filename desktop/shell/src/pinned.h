// The apps pinned to the dock: desktop file IDs in the setting Dock/pinned
// of ~/.config/mfruitos/shell.conf, or of /etc/xdg/mfruitos/shell.conf when
// the person has not set them. The dock shows them; the home screen leaves
// them out, as a phone does.
#pragma once

#include <QStringList>

namespace Pinned {
// The pinned apps when no setting gives them.
QStringList defaults();
// The pinned apps the settings give, or the defaults.
QStringList apps();
} // namespace Pinned
