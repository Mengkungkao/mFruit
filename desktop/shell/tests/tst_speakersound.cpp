// The sound of a Bluetooth speaker that linked without it: SpeakerSound,
// with a stand-in for BlueZ, and its waits cut to milliseconds. Nothing here
// reaches a bus or a radio.
#include "speakersound.h"

#include <QElapsedTimer>
#include <QTest>
#include <QTimer>

#include <functional>
#include <memory>

using namespace Qt::StringLiterals;

namespace {

const QString speaker = u"/org/bluez/hci0/dev_AA"_s;
const QString headphones = u"/org/bluez/hci0/dev_BB"_s;
const QString refused = u"br-connection-page-timeout"_s;

SpeakerSound::Waits quick()
{
    SpeakerSound::Waits waits;
    waits.settle = 20;
    waits.retry = 30;
    waits.steady = 100;
    return waits;
}

// BlueZ: what it is asked, and how it answers.
class Radio
{
public:
    QStringList asked;
    // The answer to each, at once; without it they wait in answers.
    std::function<QString(const QString &)> answer;
    QList<SpeakerSound::Done> answers;

    std::unique_ptr<SpeakerSound> make(const SpeakerSound::Waits &waits = quick())
    {
        return std::make_unique<SpeakerSound>(
            [this](const QString &path, const SpeakerSound::Done &done) {
                asked << path;
                if (answer)
                    done(answer(path));
                else
                    answers << done;
            },
            waits);
    }
};

// Long enough for everything that could still happen.
void settle()
{
    QTest::qWait(250);
}

QVariantMap device(const QStringList &uuids, bool connected = true, bool paired = true, bool trusted = true)
{
    return {{u"UUIDs"_s, uuids}, {u"Connected"_s, connected}, {u"Paired"_s, paired}, {u"Trusted"_s, trusted}};
}

} // namespace

class TestSpeakerSound : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // Which devices are speakers that are linked, and which of them play.
    void finds_data()
    {
        QTest::addColumn<QVariantMap>("properties");
        QTest::addColumn<QStringList>("transports");
        QTest::addColumn<bool>("found");
        QTest::addColumn<bool>("sound");
        const QString sink = u"0000110b-0000-1000-8000-00805f9b34fb"_s;
        const QString source = u"0000110a-0000-1000-8000-00805f9b34fb"_s;
        const QString remote = u"0000110e-0000-1000-8000-00805f9b34fb"_s;
        const QString keys = u"00001124-0000-1000-8000-00805f9b34fb"_s;
        QVariantMap blocked = device({sink});
        blocked.insert(u"Blocked"_s, true);

        QTest::newRow("a speaker without its sound") << device({remote, sink}) << QStringList{} << true << false;
        QTest::newRow("a speaker with it") << device({sink}) << QStringList{speaker + u"/sep1/fd3"_s} << true << true;
        QTest::newRow("another device's sound") << device({sink}) << QStringList{speaker + u"BB/fd0"_s} << true << false;
        QTest::newRow("capital letters") << device({sink.toUpper()}) << QStringList{} << true << false;
        QTest::newRow("a keyboard") << device({keys}) << QStringList{} << false << false;
        QTest::newRow("a phone or a computer") << device({source, sink}) << QStringList{} << false << false;
        QTest::newRow("not linked") << device({sink}, false) << QStringList{} << false << false;
        QTest::newRow("still being paired") << device({sink}, true, false) << QStringList{} << false << false;
        QTest::newRow("not trusted") << device({sink}, true, true, false) << QStringList{} << false << false;
        QTest::newRow("blocked") << blocked << QStringList{} << false << false;
    }

    void finds()
    {
        QFETCH(QVariantMap, properties);
        QFETCH(QStringList, transports);
        QFETCH(bool, found);
        QFETCH(bool, sound);
        const auto speakers = SpeakerSound::speakers({{speaker, properties}}, QSet<QString>(transports.cbegin(), transports.cend()));
        QCOMPARE(speakers.contains(speaker), found);
        QCOMPARE(speakers.value(speaker), sound);
    }

    void connectsTheSoundOnce()
    {
        Radio radio;
        std::unique_ptr<SpeakerSound> sound;
        radio.answer = [&](const QString &path) {
            sound->update({{path, true}});
            return QString();
        };
        sound = radio.make();
        sound->update({{speaker, false}});
        QVERIFY(radio.asked.isEmpty()); // It may be about to come.
        settle();
        QCOMPARE(radio.asked, QStringList{speaker});
    }

    void leavesASpeakerThatPlays()
    {
        Radio radio;
        const auto sound = radio.make();
        sound->update({{speaker, true}});
        settle();
        QVERIFY(radio.asked.isEmpty());
    }

    void leavesSoundThatComesByItself()
    {
        Radio radio;
        const auto sound = radio.make();
        sound->update({{speaker, false}});
        sound->update({{speaker, true}});
        settle();
        QVERIFY(radio.asked.isEmpty());
    }

    // As when the person disconnects it: the sound goes, then the link.
    void leavesASpeakerThatGoes()
    {
        Radio radio;
        const auto sound = radio.make();
        sound->update({{speaker, true}});
        QTest::qWait(150);
        sound->update({{speaker, false}});
        sound->update({});
        settle();
        QVERIFY(radio.asked.isEmpty());
    }

    // BlueZ says things about the other devices all the time.
    void otherNewsDoesNotPutItOff()
    {
        Radio radio;
        const auto sound = radio.make();
        QElapsedTimer since;
        since.start();
        while (radio.asked.isEmpty() && since.elapsed() < 1000) {
            sound->update({{speaker, false}});
            QTest::qWait(5);
        }
        QCOMPARE(radio.asked, QStringList{speaker});
    }

    void triesAgainOnceWhenRefused()
    {
        Radio radio;
        radio.answer = [](const QString &) { return refused; };
        const auto sound = radio.make();
        sound->update({{speaker, false}});
        settle();
        QCOMPARE(radio.asked, (QStringList{speaker, speaker}));
        // Nor later, whatever else is new.
        sound->update({{speaker, false}, {headphones, true}});
        settle();
        QCOMPARE(radio.asked.size(), 2);
    }

    // BlueZ says yes, and there is no sound.
    void triesAgainOnceWhenItDidNotHelp()
    {
        Radio radio;
        radio.answer = [](const QString &) { return QString(); };
        const auto sound = radio.make();
        sound->update({{speaker, false}});
        settle();
        QCOMPARE(radio.asked.size(), 2);
    }

    void asksOneThingAtATime()
    {
        Radio radio;
        const auto sound = radio.make();
        sound->update({{speaker, false}});
        settle();
        QCOMPARE(radio.asked.size(), 1);
        radio.answers.takeFirst()(refused);
        settle();
        QCOMPARE(radio.asked.size(), 2);
    }

    void aNewLinkStartsAfresh()
    {
        Radio radio;
        radio.answer = [](const QString &) { return refused; };
        const auto sound = radio.make();
        sound->update({{speaker, false}});
        settle();
        sound->update({});
        sound->update({{speaker, false}});
        settle();
        QCOMPARE(radio.asked.size(), 4);
    }

    // As when WirePlumber is started again, which ScreenSound does.
    void bringsBackSoundThatWasThere()
    {
        Radio radio;
        std::unique_ptr<SpeakerSound> sound;
        radio.answer = [&](const QString &path) {
            sound->update({{path, true}});
            return QString();
        };
        sound = radio.make();
        for (int i = 1; i <= 4; ++i) {
            sound->update({{speaker, true}});
            QTest::qWait(150);
            sound->update({{speaker, false}});
            QTRY_COMPARE(radio.asked.size(), i);
        }
    }

    // As when a phone takes the speaker each time: no tug of war.
    void leavesSoundThatIsTakenAway()
    {
        Radio radio;
        std::unique_ptr<SpeakerSound> sound;
        radio.answer = [&](const QString &path) {
            sound->update({{path, true}});
            QTimer::singleShot(5, sound.get(), [&] { sound->update({{speaker, false}}); });
            return QString();
        };
        sound = radio.make();
        sound->update({{speaker, false}});
        settle();
        settle();
        QCOMPARE(radio.asked.size(), 2);
    }

    void eachSpeakerOnItsOwn()
    {
        Radio radio;
        radio.answer = [](const QString &path) { return path == speaker ? refused : QString(); };
        const auto sound = radio.make();
        sound->update({{speaker, false}, {headphones, true}});
        settle();
        QCOMPARE(radio.asked, (QStringList{speaker, speaker}));
        sound->update({{speaker, false}, {headphones, false}});
        QTRY_COMPARE(radio.asked.count(headphones), 1);
        QCOMPARE(radio.asked.count(speaker), 2);
    }

    // BlueZ takes seconds to answer; the speaker, or the shell, may be gone.
    void anAnswerThatComesLate()
    {
        Radio radio;
        auto sound = radio.make();
        sound->update({{speaker, false}});
        QTRY_COMPARE(radio.answers.size(), 1);
        sound->update({});
        radio.answers.takeFirst()(refused);
        settle();
        QCOMPARE(radio.asked.size(), 1);

        // It is back, and what the old link was answered is not its own.
        sound->update({{speaker, false}});
        QTRY_COMPARE(radio.answers.size(), 1);
        const SpeakerSound::Done old = radio.answers.takeFirst();
        sound->update({});
        sound->update({{speaker, false}});
        old(refused);
        QTRY_COMPARE(radio.answers.size(), 1);
        settle();
        QCOMPARE(radio.asked.size(), 3);

        sound.reset();
        radio.answers.takeFirst()(refused);
        settle();
        QCOMPARE(radio.asked.size(), 3);
    }
};

QTEST_GUILESS_MAIN(TestSpeakerSound)

#include "tst_speakersound.moc"
