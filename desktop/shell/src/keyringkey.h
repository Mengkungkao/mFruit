// The key of the saved passwords, for who has a passcode: their keyring opens
// with it and not with the login password (platform/system/src/keys.h).
// mfruitos-system gives it for the passcode, which it counts as at the lock
// screen, or for the password:
//
//     KeyringKey key;
//     if (key.kept())
//         key.open("123456", this, [](KeyringKey::Said said, const QByteArray &key) { ... });
#pragma once

#include <QByteArray>
#include <QString>
#include <functional>

class QObject;

class KeyringKey
{
public:
    enum Said {
        Right, // with the key
        Wrong,
        Waits, // not looked at, after the wrong ones before it
        NeedsPassword, // a passcode, and only the password works now
        AsTyped // there is none: what was typed may open them itself
    };

    // They have one. Without it nothing of this is needed.
    bool kept() const;
    // And a passcode that opens it.
    bool withPasscode() const;
    // then is called once, unless context has gone.
    void open(const QString &secret, QObject *context, std::function<void(Said, const QByteArray &)> then) const;

    // Where mfruitos-system has them; the tests have their own.
    static QString folder;

private:
    bool has(const QString &ending) const;
};
