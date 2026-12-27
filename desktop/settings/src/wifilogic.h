// What the Wi-Fi page works out from what NetworkManager says, with no D-Bus
// in it, so it can be tested on its own: the kind of security a network
// has, whether a password fits it, the networks from the access points
// (one row a name), the settings of a new connection, and words for why
// joining failed.
#pragma once

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QString>
#include <QVariantMap>

// A connection's settings as NetworkManager takes and gives them:
// a{sa{sv}}, setting name to its properties.
using NMSettings = QMap<QString, QVariantMap>;

namespace WifiLogic {

// NetworkManager's NM80211ApFlags and NM80211ApSecurityFlags.
constexpr uint apFlagPrivacy = 0x1;
constexpr uint keyMgmtPsk = 0x100;
constexpr uint keyMgmt8021x = 0x200;
constexpr uint keyMgmtSae = 0x400;
constexpr uint keyMgmtOwe = 0x800;
constexpr uint keyMgmtOweTransition = 0x1000;
constexpr uint keyMgmtEapSuiteB192 = 0x2000;

// NetworkManager's NMDeviceState values the page uses.
enum DeviceState : uint {
    StateUnavailable = 20,
    StateDisconnected = 30,
    StatePrepare = 40,
    StateNeedAuth = 60,
    StateActivated = 100,
    StateDeactivating = 110,
    StateFailed = 120,
};

// How a network is secured: "open", "owe" (open, but encrypted), "psk"
// (WPA or WPA2 Personal, and WPA3 networks that take WPA2 too), "sae" (WPA3
// Personal only), "wep" or "enterprise" (WPA with a user name, 802.1X).
QString security(uint flags, uint wpaFlags, uint rsnFlags);
// Whether the page can join a network secured so: not WEP or enterprise.
bool supported(const QString &security);
// Whether joining needs a password.
bool needsPassword(const QString &security);
// Why a password does not fit, or "" when it does: WPA's are 8 to 63
// characters, or 64 hexadecimal digits; WPA3's at least one character.
QString passwordProblem(const QString &security, const QString &password);
// 1, 2 or 3 bars, from NetworkManager's 0 to 100.
int bars(int strength);

// The band of a frequency in MHz: "2.4 GHz", "5 GHz" or "6 GHz", or "".
QString band(uint frequency);

struct AccessPoint {
    QByteArray ssid;
    int strength = 0;
    QString security;
    // In MHz.
    uint frequency = 0;
};

struct Network {
    QString ssid;
    QByteArray rawSsid;
    int strength = 0;
    QString security;

    bool operator==(const Network &other) const = default;
};

// One network a name, with the signal and the security of its strongest
// access point. Hidden networks (no name) are left out. Sorted by name,
// case and accents aside, so a network keeps its place as its signal
// changes.
QList<Network> networks(const QList<AccessPoint> &accessPoints);
// Whether a comes before b in that order.
bool lessByName(const QString &a, const QString &b);

// The settings of a new connection to a network, for
// AddAndActivateConnection: joined by itself from now on, the password
// kept by NetworkManager for everyone on the computer.
NMSettings connectionSettings(const QByteArray &ssid, const QString &security, const QString &password,
                              bool hidden = false);

// What to say when joining ended in NetworkManager's state FAILED, for its
// NMDeviceStateReason.
QString failureMessage(uint reason);
// Whether that reason means the password was wrong (or missing).
bool wrongPassword(uint reason);

} // namespace WifiLogic
