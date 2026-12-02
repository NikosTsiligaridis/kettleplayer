// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include "app/CommandLine.h"

using namespace kp;

class TestCommandLine : public QObject {
    Q_OBJECT
private slots:
    void parsesContentAndStdin() {
        const CliOptions o = parseCommandLine({"movie.mkv", "-"});
        QCOMPARE(o.content.size(), 2);
        QVERIFY(o.content.contains("movie.mkv"));
        QVERIFY(o.wantsStdin());
    }

    void parsesAppendAndInsert() {
        QVERIFY(parseCommandLine({"/add", "a.mp4"}).append);
        QVERIFY(parseCommandLine({"/insert", "a.mp4"}).insertNext);
    }

    void parsesSeekTimeForms() {
        QCOMPARE(parseCommandLine({"/seek=1800"}).seekSeconds.value(), 1800.0);
        QCOMPARE(parseCommandLine({"/seek=00:30:00"}).seekSeconds.value(), 1800.0);
        QCOMPARE(parseCommandLine({"/seek=30:00"}).seekSeconds.value(), 1800.0);
        QCOMPARE(parseCommandLine({"/seek=00:00:01.5"}).seekSeconds.value(), 1.5);
    }

    void rejectsBadSeek() {
        QVERIFY(!parseCommandLine({"/seek=abc"}).seekSeconds.has_value());
    }

    void parsesVolumeAndTitle() {
        QCOMPARE(parseCommandLine({"/volume=80"}).volume.value(), 80);
        QCOMPARE(parseCommandLine({"/title=\"My Clip\""}).title, QString("My Clip"));
    }

    void parsesSubsAndAudioRepeatable() {
        const CliOptions o = parseCommandLine({"/sub=a.srt", "/sub=b.srt", "/aud=x.ac3"});
        QCOMPARE(o.subtitles.size(), 2);
        QCOMPARE(o.externalAudio.size(), 1);
    }

    void parsesPreset() {
        QCOMPARE(parseCommandLine({"config=Night"}).preset, QString("Night"));
    }

    // Regression: absolute Linux paths start with '/' and must NOT be eaten as
    // PotPlayer-style switches.
    void absolutePathIsContent() {
        const CliOptions o = parseCommandLine(
            {"/run/media/user/Disk/~clips/DJI_0020_D.MP4"});
        QCOMPARE(o.content.size(), 1);
        QCOMPARE(o.content.first(), QString("/run/media/user/Disk/~clips/DJI_0020_D.MP4"));
    }

    void absolutePathMixedWithSwitches() {
        const CliOptions o = parseCommandLine(
            {"/new", "/home/me/a.mkv", "/seek=60", "/tmp/b.mp4"});
        QVERIFY(o.newInstance);
        QCOMPARE(o.seekSeconds.value(), 60.0);
        QCOMPARE(o.content, QStringList({"/home/me/a.mkv", "/tmp/b.mp4"}));
    }

    void unknownSlashTokenIsContent() {
        // "/media" is not a switch name → treat as a path.
        QCOMPARE(parseCommandLine({"/media"}).content, QStringList({"/media"}));
    }

    // Launchers with Exec=… %U pass file:// URLs (percent-encoded).
    void fileUrlBecomesLocalPath() {
        const CliOptions o = parseCommandLine(
            {"file:///run/media/user/Disk/~clips/DJI%200020.MP4", "https://example.com/v.mp4"});
        QCOMPARE(o.content, QStringList({"/run/media/user/Disk/~clips/DJI 0020.MP4",
                                         "https://example.com/v.mp4"}));
    }

    void timeSpecDirect() {
        QVERIFY(!parseTimeSpec("").has_value());
        QCOMPARE(parseTimeSpec("90").value(), 90.0);
        QCOMPARE(parseTimeSpec("1:01:01").value(), 3661.0);
    }
};

QTEST_APPLESS_MAIN(TestCommandLine)
#include "test_commandline.moc"
