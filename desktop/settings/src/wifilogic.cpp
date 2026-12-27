#include "wifilogic.h"
#include "searchtext.h"

#include <QHash>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace WifiLogic {

QString security(uint flags, uint wpaFlags, uint rsnFlags)
{
    const uint keys = wpaFlags | rsnFlags;
    if (keys & (keyMgmt8021x | keyMgmtEapSuiteB192))
        return u"enterprise"_s;
    if (keys & keyMgmtPsk)
        return u"psk"_s;
    if (keys & keyMgmtSae)
        return u"sae"_s;
    if (keys & (keyMgmtOwe | keyMgmtOweTransition))
        return u"owe"_s;
    if (flags & apFlagPrivacy)
        return u"wep"_s;
    return u"open"_s;
}

bool supported(const QString &security)
{
    return security == u"open"_s || security == u"owe"_s || security == u"psk"_s || security == u"sae"_s;
}

bool needsPassword(const QString &security)
{
    return security == u"psk"_s || security == u"sae"_s || security == u"wep"_s || security == u"enterprise"_s;
}

QString passwordProblem(const QString &security, const QString &password)
{
    if (security == u"psk"_s) {
        if (password.size() == 64) {
            const bool hex = std::all_of(password.cbegin(), password.cend(), [](QChar c) {
                return (c >= u'0' && c <= u'9') || (c >= u'a' && c <= u'f') || (c >= u'A' && c <= u'F');
            });
            return hex ? QString() : u"A password of 64 characters must be hexadecimal digits."_s;
        }
        if (password.size() < 8)
            return u"The password needs at least 8 characters."_s;
        if (password.size() > 63)
            return u"The password can have at most 63 characters."_s;
        return {};
    }
    if (security == u"sae"_s)
        return password.isEmpty() ? u"Enter the password."_s : QString();
    return {};
}

QString band(uint frequency)
{
    if (frequency >= 2400 && frequency < 2500)
        return u"2.4 GHz"_s;
    if (frequency >= 4900 && frequency < 5925)
        return u"5 GHz"_s;
    if (frequency >= 5925 && frequency <= 7125)
        return u"6 GHz"_s;
    return {};
}

int bars(int strength)
{
    return strength >= 67 ? 3 : strength >= 34 ? 2 : 1;
}

bool lessByName(const QString &a, const QString &b)
{
    const QString fa = SearchText::fold(a);
    const QString fb = SearchText::fold(b);
    if (fa != fb)
        return fa < fb;
    return a < b;
}

QList<Network> networks(const QList<AccessPoint> &accessPoints)
{
    QHash<QByteArray, Network> byName;
    for (const AccessPoint &ap : accessPoints) {
        if (ap.ssid.isEmpty() || ap.ssid.count('\0') == ap.ssid.size())
            continue;
        auto it = byName.find(ap.ssid);
        if (it == byName.end()) {
            byName.insert(ap.ssid, {QString::fromUtf8(ap.ssid), ap.ssid, ap.strength, ap.security});
        } else if (ap.strength > it->strength) {
            it->strength = ap.strength;
            it->security = ap.security;
        }
    }
    QList<Network> list = byName.values();
    std::sort(list.begin(), list.end(), [](const Network &a, const Network &b) {
        if (a.ssid != b.ssid)
            return lessByName(a.ssid, b.ssid);
        return a.rawSsid < b.rawSsid;
    });
    return list;
}

NMSettings connectionSettings(const QByteArray &ssid, const QString &security, const QString &password, bool hidden)
{
    NMSettings settings;
    settings[u"connection"_s] = {
        {u"id"_s, QString::fromUtf8(ssid)},
        {u"type"_s, u"802-11-wireless"_s},
        {u"autoconnect"_s, true},
    };
    QVariantMap wireless = {
        {u"ssid"_s, ssid},
        {u"mode"_s, u"infrastructure"_s},
    };
    if (hidden)
        wireless[u"hidden"_s] = true;
    settings[u"802-11-wireless"_s] = wireless;
    if (security == u"psk"_s || security == u"sae"_s) {
        settings[u"802-11-wireless-security"_s] = {
            {u"key-mgmt"_s, security == u"psk"_s ? u"wpa-psk"_s : u"sae"_s},
            {u"psk"_s, password},
        };
    } else if (security == u"owe"_s) {
        settings[u"802-11-wireless-security"_s] = {{u"key-mgmt"_s, u"owe"_s}};
    }
    return settings;
}

bool wrongPassword(uint reason)
{
    // NO_SECRETS, SUPPLICANT_DISCONNECT, SUPPLICANT_CONFIG_FAILED: with a
    // wrong password, NetworkManager asks for another, finds no one to ask,
    // and gives up with one of these.
    return reason == 7 || reason == 8 || reason == 9;
}

QString failureMessage(uint reason)
{
    if (wrongPassword(reason))
        return u"The password is not right."_s;
    switch (reason) {
    case 5:  // IP_CONFIG_UNAVAILABLE
    case 15: // DHCP_START_FAILED
    case 16: // DHCP_ERROR
    case 17: // DHCP_FAILED
        return u"The network did not give this computer an address."_s;
    case 11: // SUPPLICANT_TIMEOUT
        return u"The network did not answer in time."_s;
    case 53: // SSID_NOT_FOUND
        return u"The network is not in range."_s;
    default:
        return u"The network could not be joined."_s;
    }
}

} // namespace WifiLogic
