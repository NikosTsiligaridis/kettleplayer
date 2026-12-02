// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/NaturalCompare.h"
#include <QtTest>
#include <QTemporaryDir>
#include <QRandomGenerator>
#include "app/PlaylistOps.h"
#include "app/EndAction.h"

using namespace kp;

// Minimal mpv playlist simulation: loadfile replace/append + playlist-move.
// Returns the playlist; `playing` gets the entry the last "replace" started.
static QStringList simulate(QStringList list, const QList<QStringList>& cmds, QString* playing) {
    for (const QStringList& c : cmds) {
        if (c.at(0) == QLatin1String("loadfile") && c.at(2) == QLatin1String("replace")) {
            list = {c.at(1)};
            *playing = c.at(1);
        } else if (c.at(0) == QLatin1String("loadfile") && c.at(2) == QLatin1String("append")) {
            list << c.at(1);
        } else if (c.at(0) == QLatin1String("playlist-move")) {
            applyPlaylistMove(list, c.at(1).toInt(), c.at(2).toInt());
        } else {
            qFatal("unsupported command %s", qPrintable(c.join(' ')));
        }
    }
    return list;
}

class TestPlaylistOps : public QObject {
    Q_OBJECT
private slots:
    void mpvMoveSemantics() {
        QStringList l{"a", "b", "c", "d"};
        applyPlaylistMove(l, 3, 0);              // d before a
        QCOMPARE(l, QStringList({"d", "a", "b", "c"}));
        applyPlaylistMove(l, 0, 4);              // d to end
        QCOMPARE(l, QStringList({"a", "b", "c", "d"}));
        applyPlaylistMove(l, 1, 3);              // b before d
        QCOMPARE(l, QStringList({"a", "c", "b", "d"}));
    }

    // The move sequence, replayed with mpv's semantics, must yield the target
    // for arbitrary permutations.
    void reorderReachesTargetForRandomPermutations() {
        QRandomGenerator rng(42);
        for (int round = 0; round < 200; ++round) {
            QStringList cur;
            const int n = 1 + rng.bounded(12);
            for (int i = 0; i < n; ++i) cur << QString::number(i);
            QStringList target = cur;
            for (int i = n - 1; i > 0; --i) target.swapItemsAt(i, rng.bounded(i + 1));
            QStringList sim = cur;
            for (const auto& [from, to] : movesToReorder(cur, target))
                applyPlaylistMove(sim, from, to);
            QCOMPARE(sim, target);
        }
    }

    void naturalNameSort() {
        const QStringList in{"/x/ep10.mkv", "/x/ep2.mkv", "/x/Ep1.mkv"};
        QCOMPARE(sortedPlaylist(in, SortKey::Name),
                 QStringList({"/x/Ep1.mkv", "/x/ep2.mkv", "/x/ep10.mkv"}));
        QCOMPARE(sortedPlaylist(in, SortKey::Name, true),
                 QStringList({"/x/ep10.mkv", "/x/ep2.mkv", "/x/Ep1.mkv"}));
    }

    void naturalCompareWithoutLocale() {
        const NaturalCompare n;
        QVERIFY(n.less(u"ep2", u"ep10"));
        QVERIFY(n.less(u"Ep1", u"ep2"));                      // case-insensitive
        QVERIFY(n.less(u"DJI_0009_D.MP4", u"DJI_0031_D.MP4"));
        QVERIFY(n.less(u"S01E09", u"S01E10"));
        QVERIFY(n.less(u"part 007", u"part 12"));             // leading zeros
        QVERIFY(n.less(u"a", u"a1"));                         // prefix first
        QCOMPARE(n(u"x", u"x"), 0);
        QVERIFY(n(u"01", u"1") != 0);                          // still a strict order
        QVERIFY(n.less(u"99 Luftballons", u"Abba"));          // numbers before text
    }

    void extensionAndFolderSort() {
        const QStringList in{"/b/z.mp4", "/a/y.mkv", "/b/a.mkv", "/a/x.mp4"};
        QCOMPARE(sortedPlaylist(in, SortKey::Extension),     // then by name
                 QStringList({"/b/a.mkv", "/a/y.mkv", "/a/x.mp4", "/b/z.mp4"}));
        QCOMPARE(sortedPlaylist(in, SortKey::Folder),
                 QStringList({"/a/x.mp4", "/a/y.mkv", "/b/a.mkv", "/b/z.mp4"}));
        QCOMPARE(sortedPlaylist(in, SortKey::Folder, true),
                 QStringList({"/b/z.mp4", "/b/a.mkv", "/a/y.mkv", "/a/x.mp4"}));
    }

    void trashTargets() {
        const QStringList f{"/v/a.mkv", "https://example.com/s.m3u8", "/v/c.mkv", "/v/d.mkv"};
        QCOMPARE(trashRows(f, {}, 2, false), QList<int>({2}));                // playing file
        QCOMPARE(trashRows(f, {0, 1, 3, 3}, 2, true), QList<int>({3, 0}));   // selection, URL skipped
        QCOMPARE(trashRows(f, {}, 1, false), QList<int>());                  // playing a stream
        QCOMPARE(trashRows(f, {}, -1, false), QList<int>());                 // nothing playing
        QCOMPARE(trashRows(f, {9}, 0, true), QList<int>());                  // stale selection
    }

    void moveSelectedRows() {
        QList<int> sel;
        // Up: rows 2 and 4 of 0..5 each move one step; row 0 can't move.
        QCOMPARE(reorderedRows(6, {2, 4}, -1, &sel), QList<int>({0, 2, 1, 4, 3, 5}));
        QCOMPARE(sel, QList<int>({1, 3}));
        QCOMPARE(reorderedRows(4, {0, 1}, -1, &sel), QList<int>({0, 1, 2, 3}));   // already on top
        QCOMPARE(sel, QList<int>({0, 1}));
        // Down: a block moves together.
        QCOMPARE(reorderedRows(5, {1, 2}, +1, &sel), QList<int>({0, 3, 1, 2, 4}));
        QCOMPARE(sel, QList<int>({2, 3}));
        // To the end, order kept.
        QCOMPARE(reorderedRows(5, {3, 0}, kMoveToEnd, &sel), QList<int>({1, 2, 4, 0, 3}));
        QCOMPARE(sel, QList<int>({3, 4}));
        QCOMPARE(reorderedRows(3, {7}, -1, &sel), QList<int>({0, 1, 2}));          // out of range ignored
    }

    void playlistFinishedOnlyAtTrueEnd() {
        QVERIFY(playlistFinished(true, 2, 3, false, false));    // last item, EOF
        QVERIFY(!playlistFinished(true, 1, 3, false, false));   // more to come
        QVERIFY(!playlistFinished(false, 2, 3, false, false));  // still playing
        QVERIFY(!playlistFinished(true, 2, 3, false, true));    // repeat playlist
        QVERIFY(!playlistFinished(true, 2, 3, true, false));    // repeat one
        QVERIFY(!playlistFinished(true, 0, 0, false, false));   // empty
    }

    void endActionCycles() {
        EndAction a = EndAction::Nothing;
        for (int i = 0; i < 5; ++i) a = nextEndAction(a);
        QCOMPARE(a, EndAction::Nothing);
        QCOMPARE(nextEndAction(EndAction::PowerOff), EndAction::Nothing);
    }

    void m3uRoundTripText() {
        QTemporaryDir d;
        const QString p = d.path() + "/list.m3u8";
        QVERIFY(writeM3u(p, {{"/v/a b.mkv", "A B"}, {"https://e.com/s.m3u8", ""}}));
        QFile f(p); QVERIFY(f.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(f.readAll());
        QCOMPARE(text, QString("#EXTM3U\n#EXTINF:-1,A B\n/v/a b.mkv\nhttps://e.com/s.m3u8\n"));
    }
    // Folder queue without loadfile insert-at (absent in Ubuntu 24.04's mpv 0.37).
    void siblingLoadKeepsOrder() {
        const QStringList files{"e1", "e2", "e3", "e4", "e5"};
        for (int index = 0; index < files.size(); ++index) {
            QString playing;
            const QList<QStringList> cmds = siblingLoadCommands(files, index);
            for (const QStringList& c : cmds)
                QVERIFY2(!c.join(' ').contains("insert-"), qPrintable(c.join(' ')));
            QCOMPARE(simulate({"old"}, cmds, &playing), files);
            QCOMPARE(playing, files.at(index));
        }
        QVERIFY(siblingLoadCommands({}, 0).isEmpty());
        QVERIFY(siblingLoadCommands({"a"}, 3).isEmpty());
    }

    // The first-run intro sits right before the opened file and plays first.
    void introBeforeOpenedFile() {
        QStringList files{"e1", "e2", "e3"};
        const int index = 1;                 // user opened e2
        files.insert(index, "intro");
        QString playing;
        QCOMPARE(simulate({}, siblingLoadCommands(files, index), &playing),
                 (QStringList{"e1", "intro", "e2", "e3"}));
        QCOMPARE(playing, QString("intro"));
    }

    void insertNextWithoutMpv038() {
        QString playing = "b";
        // b playing in [a b c]: x y go right after b.
        QCOMPARE(simulate({"a", "b", "c"}, insertNextCommands({"x", "y"}, 1, 3), &playing),
                 (QStringList{"a", "b", "x", "y", "c"}));
        // Playing entry is last: plain append.
        QCOMPARE(simulate({"a", "b"}, insertNextCommands({"x"}, 1, 2), &playing),
                 (QStringList{"a", "b", "x"}));
        // Nothing playing: append.
        QCOMPARE(simulate({"a"}, insertNextCommands({"x"}, -1, 1), &playing),
                 (QStringList{"a", "x"}));
    }
};

QTEST_APPLESS_MAIN(TestPlaylistOps)
#include "test_playlistops.moc"
