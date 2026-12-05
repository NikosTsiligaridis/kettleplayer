// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/CommandId.h"
#include <QtTest>
#include <QStandardPaths>
#include <QCoreApplication>
#include <QSettings>
#include <QFile>
#include "app/ConfigStore.h"

using namespace kp;

class TestConfig : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);   // isolate from real config
        QCoreApplication::setOrganizationName(QStringLiteral("KettlePlayerTest"));
        QCoreApplication::setApplicationName(QStringLiteral("KettlePlayerTest"));
    }

    void subtitleLanguagesRoundTripAndHandEdits() {
        ConfigStore c;
        c.setSubtitleLanguages({" EL", "en", "el", ""});
        QCOMPARE(c.subtitleLanguages(), QStringList({"el", "en"}));
        QSettings s;
        s.setValue(QStringLiteral("subtitles/languages"), QStringLiteral("de, fr"));   // one string
        QCOMPARE(c.subtitleLanguages(), QStringList({"de", "fr"}));
        s.setValue(QStringLiteral("subtitles/languages"), QStringList{"pt-BR"});
        QCOMPARE(c.subtitleLanguages(), QStringList({"pt-br"}));
        c.setSubtitleLanguages({});                                                 // = all languages
        QVERIFY(c.subtitleLanguages().isEmpty());
        QCOMPARE(s.value(QStringLiteral("subtitles/languages")).toString(), QString());
        s.remove(QStringLiteral("subtitles/languages"));
        QVERIFY(c.subtitleLanguages().contains(QStringLiteral("en")));             // default
    }

    void mouseActionSettings() {
        ConfigStore c;
        c.resetMouseActions();
        // PotPlayer-style defaults.
        QCOMPARE(c.mouseAction(MouseSlot::LeftClick), QStringLiteral("play-pause"));
        QCOMPARE(c.mouseAction(MouseSlot::LeftDoubleClick), QStringLiteral("toggle-fullscreen"));
        QCOMPARE(c.mouseAction(MouseSlot::RightClick), QStringLiteral("context-menu"));
        QCOMPARE(c.mouseAction(MouseSlot::MiddleClick), QStringLiteral("toggle-playlist"));
        QCOMPARE(c.mouseAction(MouseSlot::MiddleDoubleClick), QString());
        QCOMPARE(c.mouseAction(MouseSlot::WheelUp), QStringLiteral("volume-up"));
        // "Nothing" is stored and survives; a default is not written at all.
        c.setMouseAction(MouseSlot::LeftClick, QString());
        QCOMPARE(c.mouseAction(MouseSlot::LeftClick), QString());
        c.setMouseAction(MouseSlot::WheelUp, QStringLiteral("seek-forward"));
        QCOMPARE(c.mouseAction(MouseSlot::WheelUp), QStringLiteral("seek-forward"));
        c.setMouseAction(MouseSlot::RightClick, QStringLiteral("context-menu"));
        QSettings s;
        QVERIFY(!s.contains(QStringLiteral("mouse/right-click")));
        // A hand-edited unknown action falls back to the default.
        s.setValue(QStringLiteral("mouse/middle-click"), QStringLiteral("format-disk"));
        QCOMPARE(c.mouseAction(MouseSlot::MiddleClick), QStringLiteral("toggle-playlist"));
        c.resetMouseActions();
        QCOMPARE(c.mouseAction(MouseSlot::LeftClick), QStringLiteral("play-pause"));
        // Mouse seek step: default 5 s, kept in range.
        QSettings().remove(QStringLiteral("seek/mouse"));
        QCOMPARE(c.seekMouse(), 5);
        c.setSeekMouse(30);
        QCOMPARE(c.seekMouse(), 30);
        c.setSeekMouse(0);
        QCOMPARE(c.seekMouse(), 1);
        // Dragging the window by the video: on by default, persists.
        QSettings().remove(QStringLiteral("mouse/dragWindow"));
        QVERIFY(c.dragWindowByVideo());
        c.setDragWindowByVideo(false);
        QVERIFY(!c.dragWindowByVideo());
        c.setDragWindowByVideo(true);
        QSettings().remove(QStringLiteral("seek/mouse"));
        // Keyframe jumps: off unless chosen.
        QSettings().remove(QStringLiteral("seek/keyframes"));
        QVERIFY(!c.seekKeyframes());
        c.setSeekKeyframes(true);
        QVERIFY(c.seekKeyframes());
        QSettings().remove(QStringLiteral("seek/keyframes"));
        // Every offered action is a real command.
        for (const MouseAction& a : kp::mouseActions())
            QVERIFY2(a.token.isEmpty() || commandTokens().contains(a.token), qPrintable(a.token));
        for (const MouseSlotInfo& i : mouseSlots())
            QVERIFY(isMouseAction(i.defaultToken));
    }

    void introPlaysOnlyOnce() {
        ConfigStore c;
        QSettings().remove(QStringLiteral("intro/played"));
        QVERIFY(!c.introPlayed());          // fresh install: intro pending
        c.setIntroPlayed(true);
        QVERIFY(c.introPlayed());
        QSettings().remove(QStringLiteral("intro/played"));
    }

    void apiKeyStoredOwnerOnly() {
        ConfigStore c;
        c.setOpenSubtitlesApiKey(QStringLiteral("  test-key  "));
        QCOMPARE(c.openSubtitlesApiKey(), QStringLiteral("test-key"));
        const QFile::Permissions p = QFile::permissions(QSettings().fileName());
        QVERIFY(!(p & (QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup | QFile::WriteOther)));
        c.setVolume(42);                                   // any later save rewrites the file
        { QSettings s; s.sync(); }
        const QFile::Permissions p2 = QFile::permissions(QSettings().fileName());
        QVERIFY2(!(p2 & (QFile::ReadGroup | QFile::ReadOther)), "key file became readable by others");
        c.setOpenSubtitlesApiKey(QString());
        QVERIFY(c.openSubtitlesApiKey().isEmpty());
    }

    void volumeRoundTrips() {
        ConfigStore c;
        c.setVolume(73);
        QCOMPARE(ConfigStore().volume(), 73);
    }

    void resumeStoresMidFile() {
        ConfigStore c;
        const QString f = QStringLiteral("/movies/ep1.mkv");
        c.saveResumePosition(f, 600.0, 1800.0);     // 10 min into 30 min
        QCOMPARE(ConfigStore().resumePosition(f), 600.0);
    }

    void resumeSkipsNearStart() {
        ConfigStore c;
        const QString f = QStringLiteral("/movies/ep2.mkv");
        c.saveResumePosition(f, 5.0, 1800.0);       // too early → not stored
        QCOMPARE(ConfigStore().resumePosition(f), -1.0);
    }

    void resumeSkipsNearEnd() {
        ConfigStore c;
        const QString f = QStringLiteral("/movies/ep3.mkv");
        c.saveResumePosition(f, 1795.0, 1800.0);    // ~finished → cleared
        QCOMPARE(ConfigStore().resumePosition(f), -1.0);
    }

    void rememberToggleDisables() {
        ConfigStore c;
        const QString f = QStringLiteral("/movies/ep4.mkv");
        c.saveResumePosition(f, 600.0, 1800.0);
        c.setRememberPositions(false);
        QCOMPARE(ConfigStore().resumePosition(f), -1.0);   // reads suppressed
        c.setRememberPositions(true);
        QCOMPARE(ConfigStore().resumePosition(f), 600.0);  // still stored
    }

    void recentIsNewestFirstDedupedAndCapped() {
        ConfigStore c;
        c.clearRecent();
        c.addRecent("/a.mkv"); c.addRecent("/b.mkv"); c.addRecent("/a.mkv");
        QCOMPARE(c.recentFiles(), QStringList({"/a.mkv", "/b.mkv"}));
        for (int i = 0; i < 40; ++i) c.addRecent(QString("/f%1.mkv").arg(i));
        QCOMPARE(c.recentFiles().size(), ConfigStore::kMaxRecent);
        QCOMPARE(c.recentFiles().first(), QString("/f39.mkv"));
        c.clearRecent();
        QVERIFY(c.recentFiles().isEmpty());
    }

    void presetsRoundTripSettingsButNotSessionState() {
        ConfigStore c;
        c.setSeekSteps(7, 70, 700);
        c.setHwdecMode("no");
        c.setVolume(42);                           // session state
        c.addRecent("/movie.mkv");                 // session state
        QVERIFY(c.savePreset("Night"));
        QVERIFY(c.presetNames().contains("Night"));

        c.setSeekSteps(5, 60, 600);
        c.setHwdecMode("auto-safe");
        c.setVolume(90);
        QVERIFY(c.loadPreset("Night"));
        QCOMPARE(c.seekSmall(), 7);
        QCOMPARE(c.hwdecMode(), QString("no"));
        QCOMPARE(c.volume(), 90);                  // untouched by the preset
        QVERIFY(c.recentFiles().contains("/movie.mkv"));

        QVERIFY(c.deletePreset("Night"));
        QVERIFY(!c.loadPreset("Night"));
    }

    void presetNamesAreSanitised() {
        QVERIFY(ConfigStore::isValidPresetName("Movie night (HDR)"));
        QVERIFY(!ConfigStore::isValidPresetName("../evil"));
        QVERIFY(!ConfigStore::isValidPresetName("a/b"));
        QVERIFY(!ConfigStore::isValidPresetName(""));
        QVERIFY(!ConfigStore::isValidPresetName(".hidden"));
    }

    void distinctPathsDoNotCollide() {
        ConfigStore c;
        c.saveResumePosition(QStringLiteral("/a/x.mkv"), 100.0, 1000.0);
        c.saveResumePosition(QStringLiteral("/b/x.mkv"), 200.0, 1000.0);
        QCOMPARE(ConfigStore().resumePosition(QStringLiteral("/a/x.mkv")), 100.0);
        QCOMPARE(ConfigStore().resumePosition(QStringLiteral("/b/x.mkv")), 200.0);
    }
};

QTEST_MAIN(TestConfig)
#include "test_config.moc"
