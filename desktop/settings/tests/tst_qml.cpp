// The Settings window driven with the keyboard and the mouse, off screen:
// tests/qml/tst_*.qml (Qt Quick Test). The module MFruit.Settings is linked
// in, as in mfruit-settings; MFruit comes from QML_IMPORT_PATH.
#include <QQmlExtensionPlugin>
#include <QtQuickTest>

Q_IMPORT_QML_PLUGIN(MFruit_SettingsPlugin)

QUICK_TEST_MAIN(settings)
