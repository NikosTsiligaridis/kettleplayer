// SPDX-License-Identifier: GPL-3.0-or-later
#include <unistd.h>
#include <QtTest>
#include <QTemporaryDir>
#include "subs/SubtitleSearch.h"
#include "subs/SrtCues.h"

using namespace kp;

namespace {
QString writeFile(const QTemporaryDir& dir, const QString& name, const QByteArray& data) {
    const QString p = dir.filePath(name);
    QFile f(p);
    if (!f.open(QIODevice::WriteOnly))
        return {};
    f.write(data);
    return p;
}
QByteArray pattern(int n, int mul, int add) {
    QByteArray b(n, Qt::Uninitialized);
    for (int i = 0; i < n; ++i) b[i] = char((i * mul + add) % 256);
    return b;
}
} // namespace

class TestSubtitles : public QObject {
    Q_OBJECT
private slots:
    // Reference values computed independently (Python struct, same algorithm as the OpenSubtitles docs).
    void movieHash() {
        QTemporaryDir dir;
        qint64 size = 0;
        QCOMPARE(openSubtitlesHash(writeFile(dir, "big.bin", pattern(200000, 7, 3)), &size),
                 QStringLiteral("60a0df1f5fa2cd40"));
        QCOMPARE(size, 200000);
        // < 128 KiB: the head and tail windows overlap.
        QCOMPARE(openSubtitlesHash(writeFile(dir, "small.bin", pattern(100000, 13, 5))),
                 QStringLiteral("e09f6020dfa1c6a0"));
        QVERIFY(openSubtitlesHash(dir.filePath("missing.bin")).isEmpty());
    }

    void queryFromFileName_data() {
        QTest::addColumn<QString>("file");
        QTest::addColumn<QString>("query");
        QTest::newRow("tv") << "The.Big.Show.S01E02.1080p.WEB-DL.x264-GRP.mkv" << "The Big Show S01E02";
        QTest::newRow("movie+year") << "Some.Movie.2019.2160p.UHD.BluRay.x265-ABC.mkv" << "Some Movie 2019";
        QTest::newRow("underscores") << "my_home_video.mp4" << "my home video";
        QTest::newRow("brackets") << "[Group] Anime Title - 05 [1080p].mkv" << "Anime Title - 05";
        QTest::newRow("plain") << "Big Buck Bunny.mp4" << "Big Buck Bunny";
        QTest::newRow("path") << "/media/x/Film.Name.720p.mkv" << "Film Name";
        QTest::newRow("hyphen") << "Spider-Man.mkv" << "Spider-Man";
        QTest::newRow("dji") << "DJI_20240101120000_0020_D.MP4" << "DJI 20240101120000 0020 D";
    }
    void queryFromFileName() {
        QFETCH(QString, file);
        QFETCH(QString, query);
        QCOMPARE(searchQueryFromFileName(file), query);
    }

    // Matches what the live API redirects to (verified 2026-11-16).
    void canonicalQueryForm() {
        QCOMPARE(canonicalQuery({{"query", "Big Buck Bunny"}, {"languages", "en"}}),
                 QStringLiteral("languages=en&query=big+buck+bunny"));
        QCOMPARE(canonicalQuery({{"moviehash", "8E245D9679D31E12"}, {"languages", "el,en"}}),
                 QStringLiteral("languages=el,en&moviehash=8e245d9679d31e12"));
        QCOMPARE(canonicalQuery({{"query", "café & co"}}),
                 QStringLiteral("query=caf%C3%A9+%26+co"));
    }

    void parseSearch() {
        const QByteArray json = R"({"total_count":2,"page":1,"data":[
          {"id":"1","type":"subtitle","attributes":{"language":"en","download_count":50,
            "release":"Big.Buck.Bunny.2008.1080p","moviehash_match":false,
            "feature_details":{"title":"Big Buck Bunny","year":2008},
            "files":[{"file_id":111,"file_name":"bbb.en.srt"}]}},
          {"id":"2","type":"subtitle","attributes":{"language":"el","download_count":5,
            "release":"BBB.720p","moviehash_match":true,
            "feature_details":{"title":"Big Buck Bunny","year":2008},
            "files":[{"file_id":222,"file_name":"bbb.el.srt"},{"file_id":223,"file_name":"cd2.srt"}]}}
        ]})";
        QString err;
        const QList<SubtitleResult> r = parseOpenSubtitlesSearch(json, &err);
        QVERIFY(err.isEmpty());
        QCOMPARE(r.size(), 3);
        QCOMPARE(r[0].fileId, QStringLiteral("222"));     // hash match first
        QVERIFY(r[0].hashMatch);
        QCOMPARE(r[0].language, QStringLiteral("el"));
        QCOMPARE(r[0].title, QStringLiteral("Big Buck Bunny (2008)"));
        QCOMPARE(r[2].fileId, QStringLiteral("111"));
        QCOMPARE(r[2].downloads, 50);
        QCOMPARE(r[2].release, QStringLiteral("Big.Buck.Bunny.2008.1080p"));
    }

    void parseErrors() {
        QString err;
        QVERIFY(parseOpenSubtitlesSearch("<html>", &err).isEmpty());
        QVERIFY(!err.isEmpty());
        err.clear();
        QVERIFY(parseOpenSubtitlesSearch(R"({"message":"You cannot consume this service"})", &err).isEmpty());
        QCOMPARE(err, QStringLiteral("You cannot consume this service"));
    }

    void hashSearchWithoutMatchField() {
        const QByteArray json = R"({"data":[{"attributes":{"language":null,"download_count":1,
            "files":[{"file_id":9,"file_name":"x.srt"}]}}]})";
        QVERIFY(parseOpenSubtitlesSearch(json, nullptr, true).value(0).hashMatch);
        QVERIFY(!parseOpenSubtitlesSearch(json, nullptr, false).value(0).hashMatch);
        QVERIFY(parseOpenSubtitlesSearch(json).value(0).language.isEmpty());   // null language
    }

    void extension() {
        QCOMPARE(subtitleExtFromName("Movie.ASS"), QStringLiteral("ass"));
        QCOMPARE(subtitleExtFromName("evil.exe"), QStringLiteral("srt"));
        QCOMPARE(subtitleExtFromName(""), QStringLiteral("srt"));
    }

    void saveNextToVideoReuseAndNoClobber() {
        QTemporaryDir dir, cache;
        const QString video = writeFile(dir, "My.Clip.mp4", "v");
        QString err;
        const QString a = saveSubtitleFile(video, "EN", "../../etc/x.srt", "one", cache.path(), &err);
        QCOMPARE(a, dir.filePath("My.Clip.en.srt"));           // our name, not the server's path
        QCOMPARE(saveSubtitleFile(video, "en", "x.srt", "one", cache.path()), a);   // identical → reused
        QCOMPARE(saveSubtitleFile(video, "en", "x.srt", "two", cache.path()),
                 dir.filePath("My.Clip.en.2.srt"));            // different → never overwritten
        QFile f(a);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("one"));
    }

    void saveFallsBackWhenFolderReadOnly() {
        if (::geteuid() == 0)
            QSKIP("root can write to read-only folders (e.g. in a build container)");
        QTemporaryDir dir, cache;
        const QString video = writeFile(dir, "clip.mkv", "v");
        QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::ExeOwner);
        const QString p = saveSubtitleFile(video, "el", "a.ass", "x", cache.filePath("subs"));
        QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QCOMPARE(p, cache.filePath("subs/clip.el.ass"));
    }

    void saveKeepsLocalNameIntact() {                   // needed for mpv's auto-load match
        QTemporaryDir dir, cache;
        const QString video = writeFile(dir, "Odd: name?.mkv", "v");
        QCOMPARE(saveSubtitleFile(video, "en", "s.srt", "x", cache.path()),
                 dir.filePath("Odd: name?.en.srt"));
    }

    void saveForStream() {
        QTemporaryDir cache;
        QCOMPARE(saveSubtitleFile("https://example.org/v/show.m3u8?x=1", "en", "s.srt", "x", cache.path()),
                 cache.filePath("show.en.srt"));
        QCOMPARE(saveSubtitleFile("https://example.org/v/a:b%3F.mp4", "en", "s.srt", "x", cache.path()),
                 cache.filePath("a_b_.en.srt"));                // URL-derived names are cleaned
    }

    void srtFormatting() {
        QCOMPARE(srtTimestamp(3723.4504), QStringLiteral("01:02:03,450"));
        QCOMPARE(srtTimestamp(-1), QStringLiteral("00:00:00,000"));
        QCOMPARE(formatSrt({{0.5, 2, "Hi"}, {3, 4.25, "There"}}),
                 QStringLiteral("1\n00:00:00,500 --> 00:00:02,000\nHi\n\n2\n00:00:03,000 --> 00:00:04,250\nThere\n\n"));
    }

    // Shape taken from a real whisper-server 1.9.2 reply (2026-11-16).
    void whisperReply() {
        const QByteArray json = R"J({"task":"transcribe","language":"english","duration":30.0,
          "segments":[
            {"id":0,"text":" And so my fellow Americans","start":0.0,"end":7.01,"no_speech_prob":0.01},
            {"id":1,"text":" [BLANK_AUDIO]","start":7.01,"end":10.0,"no_speech_prob":0.93},
            {"id":2,"text":" (wind blowing)","start":10.0,"end":12.0},
            {"id":3,"text":"   ","start":12.0,"end":13.0},
            {"id":4,"text":" ask not","start":13.0,"end":35.0}]})J";
        const WhisperChunk c = parseWhisperReply(json, 100, 130);
        QVERIFY(c.ok);
        QCOMPARE(c.language, QStringLiteral("english"));
        QCOMPARE(c.cues.size(), 2);
        QCOMPARE(c.cues[0].start, 100.0);
        QCOMPARE(c.cues[0].text, QStringLiteral("And so my fellow Americans"));
        QCOMPARE(c.cues[1].end, 130.0);                    // clamped to the chunk
        QVERIFY(!parseWhisperReply("oops", 0, 30).ok);
        const WhisperChunk e = parseWhisperReply(R"({"error":"failed to read audio"})", 0, 30);
        QVERIFY(!e.ok);
        QCOMPARE(e.error, QStringLiteral("failed to read audio"));
    }

    void chunkBoundary() {
        // Last cue runs into the chunk end → dropped, next chunk resumes at its start.
        QList<Cue> cues{{60, 64, "a"}, {80, 89.6, "cut off mid"}};
        QCOMPARE(settleChunk(cues, 60, 90, false), 80.0);
        QCOMPARE(cues.size(), 1);
        // Ends well before the boundary → whole chunk done.
        QList<Cue> ok{{60, 70, "a"}};
        QCOMPARE(settleChunk(ok, 60, 90, false), 90.0);
        // End of media: keep everything.
        QList<Cue> end{{60, 89.9, "b"}};
        QCOMPARE(settleChunk(end, 60, 90, true), 90.0);
        QCOMPARE(end.size(), 1);
        // One long cue from the chunk start: keep (otherwise it would loop forever).
        QList<Cue> lone{{61, 89.9, "c"}};
        QCOMPARE(settleChunk(lone, 60, 90, false), 90.0);
        QCOMPARE(lone.size(), 1);
    }

    void missedSpeech() {
        // Real case: talk all through 0–30 s, whisper returned one line at 25–27 s.
        const QList<QPair<double, double>> speech{{2.9, 9.6}, {9.7, 11.9}, {12.2, 15.1}, {25.3, 42.5}};
        QList<Cue> skipped{{25.3, 27.2, "one line"}};
        QCOMPARE(firstMissedSpeech(skipped, speech, 0, 30), 2.9);
        // Everything got text (gaps under 3 s between cues are normal).
        QList<Cue> full{{2.9, 6.0, "a"}, {7.0, 9.6, "b"}, {9.7, 15.1, "c"}, {25.3, 29.0, "d"}};
        QCOMPARE(firstMissedSpeech(full, speech, 0, 30), 30.0);
        // A long stretch inside one speech region with no cue → found mid-region.
        QList<Cue> hole{{2.9, 9.6, "a"}, {9.7, 15.1, "b"}, {25.3, 27.0, "c"}};
        QCOMPARE(firstMissedSpeech(hole, speech, 0, 32), 27.0);
        // Speech beyond the range doesn't count; short uncovered bits don't either.
        QCOMPARE(firstMissedSpeech(full, speech, 0, 29.5), 29.5);
        QCOMPARE(firstMissedSpeech({}, {{1.0, 2.5}}, 0, 30), 30.0);
    }

    void tidy() {
        // From a real VAD run: a segment spanning a pause, then a "." fragment.
        QList<Cue> c{{26.85, 41.06, "for you ask what you can do for your country. And so my"},
                     {41.06, 45.77, "fellow Americans ask not what your"},
                     {50.48, 50.58, "."}};
        tidyCues(c);
        QCOMPARE(c.size(), 2);                               // "." dropped
        QCOMPARE(c[0].end, 26.85 + 1.0 + 0.1 * c[0].text.size());   // capped: not up through the pause
        QCOMPARE(c[1].start, 41.06);
        // A short fragment right after a cue joins it.
        QList<Cue> f{{69.73, 72.0, "for you, ask what you can do for"}, {72.05, 72.8, "your country."}};
        tidyCues(f);
        QCOMPARE(f.size(), 1);
        QCOMPARE(f[0].text, QStringLiteral("for you, ask what you can do for your country."));
        QCOMPARE(f[0].end, 72.8);
        // Never overlaps the next cue; very short ones still get ~0.8 s.
        QList<Cue> g{{10, 10.1, "Hi"}, {12, 13, "Next line here"}};
        tidyCues(g);
        QCOMPARE(g[0].end, 10.8);
        QList<Cue> h{{10, 10.1, "Hi"}, {10.5, 13, "Next line here that is longer"}};
        tidyCues(h);
        QVERIFY(h.size() == 1 || h[0].end <= 10.5);
    }

    // Real output of whisper-vad-speech-segments 1.9.2 (-np), centiseconds.
    void vadSegmentsAndClipping() {
        const QByteArray out = "Detected 3 speech segments:\n"
                               "Speech segment 0: start = 23.00, end = 214.00\n"
                               "Speech segment 1: start = 323.00, end = 1053.00\n"
                               "Speech segment 2: start = 2039.00, end = 2995.00\n";
        const auto speech = parseVadSegments(out, 100);
        QCOMPARE(speech.size(), 3);
        QCOMPARE(speech[0].first, 100.23);
        QCOMPARE(speech[2].second, 129.95);
        QList<Cue> cues{{100.0, 106.8, "starts in silence"},       // → 100.23
                        {106.8, 118.0, "runs into silence"},       // → ends 110.53
                        {111.0, 119.0, "Thank you."},              // nothing said → dropped
                        {119.5, 131.0, "second block"}};           // → 120.39–129.95
        clipCuesToSpeech(cues, speech);
        QCOMPARE(cues.size(), 3);
        QCOMPARE(cues[0].start, 100.23);
        QCOMPARE(cues[1].end, 110.53);
        QCOMPARE(cues[2].start, 120.39);
        QCOMPARE(cues[2].end, 129.95);
        QVERIFY(parseVadSegments("garbage", 0).isEmpty());
    }

    void boundaryRepeat() {
        const QList<Cue> have{{20.46, 26.49, "And so my fellow Americans ask not what your country can do"}};
        QList<Cue> fresh{{26.49, 32.69, "can do for you ask what you can do for your country."}};
        dropBoundaryRepeat(have, fresh, 26.49);
        QCOMPARE(fresh[0].text, QStringLiteral("for you ask what you can do for your country."));
        QList<Cue> single{{26.5, 28, "do it now"}};          // one word only: kept
        dropBoundaryRepeat(have, single, 26.49);
        QCOMPARE(single[0].text, QStringLiteral("do it now"));
        QList<Cue> all{{26.5, 27, "Can do."}};               // only the repeat: cue goes
        dropBoundaryRepeat(have, all, 26.49);
        QVERIFY(all.isEmpty());
        QList<Cue> far{{40, 42, "can do more"}};             // not adjacent: untouched
        dropBoundaryRepeat(have, far, 40);
        QCOMPARE(far[0].text, QStringLiteral("can do more"));
    }

    void mergeReplacesRange() {
        QList<Cue> all{{1, 2, "keep"}, {31, 32, "old"}, {61, 62, "later"}};
        mergeCues(all, {{30.5, 33, "new"}}, 30, 60);
        QCOMPARE(all.size(), 3);
        QCOMPARE(all[1].text, QStringLiteral("new"));
        QCOMPARE(all[2].text, QStringLiteral("later"));
    }

    void coverage() {
        Coverage c;
        QCOMPARE(c.nextGap(12), 12.0);
        c.add(10, 40);
        c.add(40.02, 70);                                  // touching → one span
        QCOMPARE(c.spans().size(), 1);
        QCOMPARE(c.nextGap(12), 70.0);
        QCOMPARE(c.nextGap(5), 5.0);
        c.add(100, 130);
        QCOMPARE(c.nextGap(70), 70.0);
        QCOMPARE(c.nextCovered(70, 1e9), 100.0);           // next chunk must stop at 100
        QCOMPARE(c.nextCovered(70, 95), 95.0);
        QCOMPARE(c.nextGap(110), 130.0);
    }

    void whisperLanguageCodes() {
        QCOMPARE(languageCodeForWhisperName("english"), QStringLiteral("en"));
        QCOMPARE(languageCodeForWhisperName("greek"), QStringLiteral("el"));
        QCOMPARE(languageCodeForWhisperName("German"), QStringLiteral("de"));
        QCOMPARE(languageCodeForWhisperName("el"), QStringLiteral("el"));
        QCOMPARE(languageCodeForWhisperName(""), QStringLiteral("und"));
        QCOMPARE(languageCodeForWhisperName("klingonese"), QStringLiteral("und"));
    }

    void savePath() {
        QCOMPARE(subtitlePathFor("/v/My.Clip.mp4", "el", "srt"), QStringLiteral("/v/My.Clip.el.srt"));
        QCOMPARE(subtitlePathFor("/v/a.mkv", "", ""), QStringLiteral("/v/a.und.srt"));
    }
};

QTEST_GUILESS_MAIN(TestSubtitles)
#include "test_subtitles.moc"
