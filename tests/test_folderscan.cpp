// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include <QTemporaryDir>
#include <QFile>
#include <QDir>
#include <QUrl>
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

    static void mkdir(const QString& path) { QVERIFY(QDir().mkpath(path)); }
    static void write(const QString& path, const QByteArray& data) {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(data);
    }

    void expandSkipsNonMedia() {
        QTemporaryDir d;
        touch(d.path(), "notes.txt"); touch(d.path(), "clip.mkv");
        const ExpandedItems e = expandForPlaylist({d.path() + "/notes.txt", d.path() + "/clip.mkv",
                                                  "https://example.com/live.m3u8"});
        QCOMPARE(e.items, QStringList({d.path() + "/clip.mkv", "https://example.com/live.m3u8"}));
        QCOMPARE(e.skipped, QStringList({d.path() + "/notes.txt"}));
        QVERIFY(expandForPlaylist({d.path() + "/notes.txt"}).items.isEmpty());
    }

    void expandFolderRecursiveNatural() {
        QTemporaryDir d;
        const QString r = d.path() + "/Show";
        mkdir(r + "/Season 10"); mkdir(r + "/Season 2"); mkdir(r + "/.hidden");
        for (const char* n : {"ep10.mkv", "ep2.mkv", "cover.jpg", "info.nfo", "list.m3u", "a.cue"})
            touch(r, n);
        touch(r + "/Season 2", "s2e1.mp4");
        touch(r + "/Season 10", "s10e1.mp4");
        touch(r + "/Season 10", "theme.flac");
        touch(r + "/.hidden", "secret.mkv");
        touch(r, ".trailer.mkv");
        const ExpandedItems e = expandForPlaylist({r});
        QCOMPARE(e.items, QStringList({r + "/ep2.mkv", r + "/ep10.mkv",
                                       r + "/Season 2/s2e1.mp4",
                                       r + "/Season 10/s10e1.mp4", r + "/Season 10/theme.flac"}));
        QVERIFY(e.skipped.isEmpty());   // folder contents are filtered silently
        QVERIFY(!e.truncated);
    }

    void expandPlaylistFiles() {
        QTemporaryDir d;
        mkdir(d.path() + "/media");
        touch(d.path() + "/media", "b.mp4");
        write(d.path() + "/list.m3u8",
              "\xEF\xBB\xBF#EXTM3U\n#EXTINF:1,A\nmedia/b.mp4\r\n\nhttp://x.org/s.ts\n"
              "media\\b.mp4\nreadme.txt\n");
        write(d.path() + "/list.pls", "[playlist]\nFile2=two.mp3\nFile1=/abs/one.mp3\nNumberOfEntries=2\n");
        const ExpandedItems m = expandForPlaylist({d.path() + "/list.m3u8"});
        QCOMPARE(m.items, QStringList({d.path() + "/media/b.mp4", "http://x.org/s.ts",
                                       d.path() + "/media/b.mp4"}));
        QVERIFY(m.skipped.isEmpty());   // entries aren't reported, only what was dropped
        const ExpandedItems p = expandForPlaylist({d.path() + "/list.pls"});
        QCOMPARE(p.items, QStringList({"/abs/one.mp3", d.path() + "/two.mp3"}));
    }

    void expandSymlinkLoopTerminates() {
        QTemporaryDir d;
        touch(d.path(), "a.mkv");
        QVERIFY(QFile::link(d.path(), d.path() + "/loop"));
        QCOMPARE(expandForPlaylist({d.path()}).items, QStringList({d.path() + "/a.mkv"}));
    }

    void expandFileUrl() {
        QTemporaryDir d;
        touch(d.path(), "my clip.mkv");
        const QString url = QUrl::fromLocalFile(d.path() + "/my clip.mkv").toString();
        QCOMPARE(expandForPlaylist({url}).items, QStringList({d.path() + "/my clip.mkv"}));
    }
};

QTEST_APPLESS_MAIN(TestFolderScan)
#include "test_folderscan.moc"
