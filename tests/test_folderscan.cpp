// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include <QTemporaryDir>
#include <QFile>
#include "app/FolderScan.h"

using namespace kp;

class TestFolderScan : public QObject {
    Q_OBJECT

    static void touch(const QString& dir, const QString& name) {
        QFile f(dir + "/" + name);
        QVERIFY(f.open(QIODevice::WriteOnly));
    }

private slots:
    void categories() {
        QCOMPARE(mediaCategory("a/b.MKV"), 'v');
        QCOMPARE(mediaCategory("x.flac"), 'a');
        QCOMPARE(mediaCategory("notes.srt"), char(0));
    }

    void similarity() {
        QVERIFY(similarNames("DJI_20240101120000_0020_D.MP4", "DJI_20240101123000_0031_D.MP4"));
        QVERIFY(similarNames("Show S01E02.mkv", "Show S01E10.mkv"));
        QVERIFY(similarNames("Great Show - 03 - The Arrival.mkv", "Great Show - 04 - Departure.mkv"));
        QVERIFY(!similarNames("holiday.mp4", "tutorial.mp4"));
    }

    void similarModeNaturalOrderAndIndex() {
        QTemporaryDir d;
        for (const char* n : {"Show S01E10.mkv", "Show S01E2.mkv", "Show S01E1.mkv",
                              "unrelated clip.mkv", "Show S01E2.srt", "song.mp3"})
            touch(d.path(), n);
        const Siblings s = siblingsFor(d.path() + "/Show S01E2.mkv", FolderMode::Similar);
        QCOMPARE(s.files.size(), 3);                         // the three episodes only
        QVERIFY(s.files[0].endsWith("Show S01E1.mkv"));
        QVERIFY(s.files[1].endsWith("Show S01E2.mkv"));
        QVERIFY(s.files[2].endsWith("Show S01E10.mkv"));     // natural, not lexical
        QCOMPARE(s.index, 1);
    }

    void allModeTakesSameCategoryOnly() {
        QTemporaryDir d;
        for (const char* n : {"a.mkv", "b.mp4", "c.mp3", "d.txt"})
            touch(d.path(), n);
        const Siblings s = siblingsFor(d.path() + "/b.mp4", FolderMode::AllInFolder);
        QCOMPARE(s.files.size(), 2);                         // a.mkv, b.mp4 (videos)
        QCOMPARE(s.index, 1);
    }

    void selectedOnlyAndNonFiles() {
        QTemporaryDir d;
        touch(d.path(), "a.mkv"); touch(d.path(), "a2.mkv");
        QCOMPARE(siblingsFor(d.path() + "/a.mkv", FolderMode::SelectedOnly).files.size(), 1);
        // URLs / missing files pass through untouched.
        const Siblings u = siblingsFor("https://example.com/v.mp4", FolderMode::Similar);
        QCOMPARE(u.files.size(), 1);
        QCOMPARE(u.index, 0);
    }
};

QTEST_APPLESS_MAIN(TestFolderScan)
#include "test_folderscan.moc"
