// What the Wi-Fi page decides without NetworkManager: a network's security
// from its flags, what is wrong with a password, signal bars, one row a
// name, the settings of a new connection, why a join failed; the list of
// countries; and the networks model changing row by row.
#include "countries.h"
#include "countrylist.h"
#include "wifi.h"
#include "wifilogic.h"

#include <QAbstractItemModelTester>
#include <QSignalSpy>
#include <QTemporaryFile>
#include <QtTest>

using namespace Qt::StringLiterals;
using namespace WifiLogic;

namespace {
WifiNetworks::Row row(const QString &ssid, int strength = 50, const QString &security = u"psk"_s)
{
    return {{ssid, ssid.toUtf8(), strength, security}, false, false};
}

QStringList names(const WifiNetworks &model)
{
    QStringList list;
    for (int i = 0; i < model.rowCount(); ++i)
        list << model.data(model.index(i), WifiNetworks::SsidRole).toString();
    return list;
}
} // namespace

class TestWifiLogic : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void securityFromFlags_data()
    {
        QTest::addColumn<uint>("flags");
        QTest::addColumn<uint>("wpa");
        QTest::addColumn<uint>("rsn");
        QTest::addColumn<QString>("security");
        QTest::newRow("open") << 0u << 0u << 0u << u"open"_s;
        QTest::newRow("wep") << apFlagPrivacy << 0u << 0u << u"wep"_s;
        QTest::newRow("wpa2") << apFlagPrivacy << 0u << keyMgmtPsk << u"psk"_s;
        QTest::newRow("wpa1") << apFlagPrivacy << keyMgmtPsk << 0u << u"psk"_s;
        QTest::newRow("wpa2/wpa3") << apFlagPrivacy << 0u << (keyMgmtPsk | keyMgmtSae) << u"psk"_s;
        QTest::newRow("wpa3") << apFlagPrivacy << 0u << keyMgmtSae << u"sae"_s;
        QTest::newRow("enhanced open") << 0u << 0u << keyMgmtOwe << u"owe"_s;
        QTest::newRow("enterprise") << apFlagPrivacy << 0u << keyMgmt8021x << u"enterprise"_s;
        QTest::newRow("suite-b") << apFlagPrivacy << 0u << keyMgmtEapSuiteB192 << u"enterprise"_s;
    }

    void securityFromFlags()
    {
        QFETCH(uint, flags);
        QFETCH(uint, wpa);
        QFETCH(uint, rsn);
        QFETCH(QString, security);
        QCOMPARE(WifiLogic::security(flags, wpa, rsn), security);
    }

    void bandFromFrequency_data()
    {
        QTest::addColumn<uint>("frequency");
        QTest::addColumn<QString>("band");
        QTest::newRow("channel 1") << 2412u << u"2.4 GHz"_s;
        QTest::newRow("channel 14") << 2484u << u"2.4 GHz"_s;
        QTest::newRow("channel 36") << 5180u << u"5 GHz"_s;
        QTest::newRow("channel 177") << 5885u << u"5 GHz"_s;
        QTest::newRow("6 GHz, channel 2") << 5935u << u"6 GHz"_s;
        QTest::newRow("6 GHz, channel 233") << 7115u << u"6 GHz"_s;
        QTest::newRow("not known") << 0u << QString();
        QTest::newRow("60 GHz") << 60480u << QString();
    }

    void bandFromFrequency()
    {
        QFETCH(uint, frequency);
        QFETCH(QString, band);
        QCOMPARE(WifiLogic::band(frequency), band);
    }

    void whatCanBeJoined()
    {
        for (const QString &s : {u"open"_s, u"owe"_s, u"psk"_s, u"sae"_s})
            QVERIFY2(supported(s), qPrintable(s));
        QVERIFY(!supported(u"wep"_s));
        QVERIFY(!supported(u"enterprise"_s));
        QVERIFY(needsPassword(u"psk"_s));
        QVERIFY(needsPassword(u"sae"_s));
        QVERIFY(!needsPassword(u"open"_s));
        QVERIFY(!needsPassword(u"owe"_s));
    }

    void passwords_data()
    {
        QTest::addColumn<QString>("security");
        QTest::addColumn<QString>("password");
        QTest::addColumn<QString>("problem");
        QTest::newRow("short") << u"psk"_s << u"1234567"_s << u"The password needs at least 8 characters."_s;
        QTest::newRow("8") << u"psk"_s << u"12345678"_s << QString();
        QTest::newRow("63") << u"psk"_s << QString(63, u'a') << QString();
        QTest::newRow("64 hex") << u"psk"_s << QString(64, u'f') << QString();
        QTest::newRow("64 not hex") << u"psk"_s << QString(64, u'g')
                                    << u"A password of 64 characters must be hexadecimal digits."_s;
        QTest::newRow("65") << u"psk"_s << QString(65, u'a') << u"The password can have at most 63 characters."_s;
        QTest::newRow("wpa3 short") << u"sae"_s << u"abc"_s << QString();
        QTest::newRow("wpa3 empty") << u"sae"_s << QString() << u"Enter the password."_s;
        QTest::newRow("open") << u"open"_s << QString() << QString();
    }

    void passwords()
    {
        QFETCH(QString, security);
        QFETCH(QString, password);
        QFETCH(QString, problem);
        QCOMPARE(passwordProblem(security, password), problem);
    }

    void signalBars()
    {
        QCOMPARE(bars(0), 1);
        QCOMPARE(bars(33), 1);
        QCOMPARE(bars(34), 2);
        QCOMPARE(bars(66), 2);
        QCOMPARE(bars(67), 3);
        QCOMPARE(bars(100), 3);
    }

    void oneRowAName()
    {
        const QList<Network> list = networks({
            {"Zebra", 40, u"psk"_s},
            {"caf\xc3\xa9", 30, u"open"_s},
            {"Cafe", 20, u"open"_s},
            {"caf\xc3\xa9", 70, u"open"_s},
            {QByteArray(), 90, u"psk"_s},
            {QByteArray(3, '\0'), 90, u"psk"_s},
            {"apple", 10, u"sae"_s},
        });
        QStringList seen;
        for (const Network &n : list)
            seen << n.ssid;
        // Hidden ones left out; sorted by name, accents and case aside.
        QCOMPARE(seen, (QStringList{u"apple"_s, u"Cafe"_s, u"café"_s, u"Zebra"_s}));
        // The strongest of the two cafés.
        QCOMPARE(list.at(2).strength, 70);
        QCOMPARE(list.at(2).rawSsid, QByteArray("caf\xc3\xa9"));
    }

    void newConnection()
    {
        const NMSettings psk = connectionSettings("Home", u"psk"_s, u"correct horse"_s);
        QCOMPARE(psk.value(u"connection"_s).value(u"id"_s).toString(), u"Home"_s);
        QCOMPARE(psk.value(u"connection"_s).value(u"type"_s).toString(), u"802-11-wireless"_s);
        QCOMPARE(psk.value(u"802-11-wireless"_s).value(u"ssid"_s).toByteArray(), QByteArray("Home"));
        QVERIFY(!psk.value(u"802-11-wireless"_s).contains(u"hidden"_s));
        QCOMPARE(psk.value(u"802-11-wireless-security"_s).value(u"key-mgmt"_s).toString(), u"wpa-psk"_s);
        QCOMPARE(psk.value(u"802-11-wireless-security"_s).value(u"psk"_s).toString(), u"correct horse"_s);

        const NMSettings sae = connectionSettings("Attic", u"sae"_s, u"pw"_s, true);
        QCOMPARE(sae.value(u"802-11-wireless-security"_s).value(u"key-mgmt"_s).toString(), u"sae"_s);
        QCOMPARE(sae.value(u"802-11-wireless"_s).value(u"hidden"_s).toBool(), true);

        const NMSettings owe = connectionSettings("Cafe", u"owe"_s, QString());
        QCOMPARE(owe.value(u"802-11-wireless-security"_s).value(u"key-mgmt"_s).toString(), u"owe"_s);
        QVERIFY(!owe.value(u"802-11-wireless-security"_s).contains(u"psk"_s));

        const NMSettings open = connectionSettings("Library", u"open"_s, QString());
        QVERIFY(!open.contains(u"802-11-wireless-security"_s));
    }

    void whyAJoinFailed()
    {
        for (uint reason : {7u, 8u, 9u}) {
            QVERIFY(wrongPassword(reason));
            QCOMPARE(failureMessage(reason), u"The password is not right."_s);
        }
        QVERIFY(!wrongPassword(53));
        QCOMPARE(failureMessage(53), u"The network is not in range."_s);
        QCOMPARE(failureMessage(17), u"The network did not give this computer an address."_s);
        QCOMPARE(failureMessage(11), u"The network did not answer in time."_s);
        QCOMPARE(failureMessage(1), u"The network could not be joined."_s);
    }

    void countries()
    {
        QTemporaryFile file;
        QVERIFY(file.open());
        file.write("# ISO 3166 alpha-2 country codes\n"
                   "#\n"
                   "#country-\n"
                   "#code\tname of country, territory, area, or subdivision\n"
                   "AX\t\xc3\x85land Islands\n"
                   "AU\tAustralia\n"
                   "GB\tBritain (UK)\n"
                   "\n"
                   "NZ\tNew Zealand\n"
                   "bad line\n");
        file.close();
        const QList<Country> list = Countries::read(file.fileName());
        QStringList codes;
        for (const Country &c : list)
            codes << c.code;
        // Sorted by name, the Å with the As.
        QCOMPARE(codes, (QStringList{u"AX"_s, u"AU"_s, u"GB"_s, u"NZ"_s}));
        QCOMPARE(Countries::name(list, u"NZ"_s), u"New Zealand"_s);
        QCOMPARE(Countries::name(list, u"XX"_s), u"XX"_s);
        QVERIFY(Countries::read(u"/nonexistent/iso3166.tab"_s).isEmpty());

        CountryList model;
        QSignalSpy changed(&model, &CountryList::changed);
        model.setSource(file.fileName());
        QCOMPARE(changed.size(), 1);
        QCOMPARE(model.countries().size(), 4);
        const auto codesOf = [](const QVariantList &found) {
            QStringList list;
            for (const QVariant &c : found)
                list << c.toMap().value(u"code"_s).toString();
            return list;
        };
        QCOMPARE(codesOf(model.matching(QString())).size(), 4);
        QCOMPARE(codesOf(model.matching(u"aland"_s)), QStringList{u"AX"_s});
        QCOMPARE(codesOf(model.matching(u"zealand new"_s)), QStringList{u"NZ"_s});
        QCOMPARE(codesOf(model.matching(u"gb"_s)), QStringList{u"GB"_s});
        QCOMPARE(codesOf(model.matching(u"a"_s)), (QStringList{u"AX"_s, u"AU"_s}));
        QCOMPARE(codesOf(model.matching(u"brit"_s)), QStringList{u"GB"_s});
        QVERIFY(model.matching(u"nowhere"_s).isEmpty());
    }

    void networksChangeRowByRow()
    {
        WifiNetworks model;
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        QSignalSpy inserted(&model, &QAbstractItemModel::rowsInserted);
        QSignalSpy removed(&model, &QAbstractItemModel::rowsRemoved);
        QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        QSignalSpy count(&model, &WifiNetworks::countChanged);

        model.update({row(u"Bakery"_s), row(u"Home"_s)});
        QCOMPARE(names(model), (QStringList{u"Bakery"_s, u"Home"_s}));
        QCOMPARE(count.size(), 1);
        // One comes between them, one goes, one gets stronger.
        model.update({row(u"Bakery"_s, 90), row(u"Cafe"_s)});
        QCOMPARE(names(model), (QStringList{u"Bakery"_s, u"Cafe"_s}));
        QCOMPARE(model.data(model.index(0), WifiNetworks::StrengthRole).toInt(), 90);
        QCOMPARE(model.data(model.index(0), WifiNetworks::BarsRole).toInt(), 3);
        QVERIFY(removed.size() >= 1);
        QVERIFY(changed.size() >= 1);
        // The same again: nothing happens.
        const qsizetype before = inserted.size() + removed.size() + changed.size();
        model.update({row(u"Bakery"_s, 90), row(u"Cafe"_s)});
        QCOMPARE(inserted.size() + removed.size() + changed.size(), before);
        model.update({});
        QCOMPARE(model.rowCount(), 0);
        QCOMPARE(reset.size(), 0);
        QCOMPARE(model.roleNames().value(WifiNetworks::SecuredRole), QByteArray("secured"));
    }
};

QTEST_GUILESS_MAIN(TestWifiLogic)
#include "tst_wifilogic.moc"
