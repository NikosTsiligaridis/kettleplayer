// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QList>
#include <QPair>
#include <QString>

namespace kp {

struct Cue {
    double start = 0;   // seconds in the media
    double end = 0;
    QString text;
};

QString srtTimestamp(double seconds);              // "01:02:03,450"
QString formatSrt(const QList<Cue>& cues);         // numbered, in the order given

// One whisper-server /inference reply (response_format=verbose_json), shifted
// by chunkStart into media time. Non-speech ("[BLANK_AUDIO]", "(music)") and
// empty segments are dropped. language: whisper's name, e.g. "english".
struct WhisperChunk {
    bool ok = false;
    QString error;
    QString language;
    QList<Cue> cues;
};
WhisperChunk parseWhisperReply(const QByteArray& json, double chunkStart, double chunkEnd);

// Speech regions printed by whisper.cpp's `whisper-vad-speech-segments`
// ("Speech segment 0: start = 23.00, end = 214.00", centiseconds), shifted by
// offset into media time.
QList<QPair<double, double>> parseVadSegments(const QByteArray& output, double offset);

// Fits cues to where speech actually is: a cue starting in silence moves to
// the first speech under it, one running into silence ends with the speech,
// and one with no speech under it at all (made up from silence/music) goes.
void clipCuesToSpeech(QList<Cue>& cues, const QList<QPair<double, double>>& speech);

// Makes whisper segments read well: drops punctuation-only cues, folds very
// short fragments into the cue before, and ends each cue when it has been up
// long enough to read (whisper stretches segments over following silence).
void tidyCues(QList<Cue>& cues);

// Chunk boundary: a last cue that runs into the end of the chunk was probably
// cut mid-sentence. Unless the chunk ends the media (or the cue is the only
// real content), drop it and report its start as where the next chunk should
// begin. Returns how far this chunk counts as done.
double settleChunk(QList<Cue>& cues, double chunkStart, double chunkEnd, bool mediaEnds);

// On rough audio whisper sometimes skips most of a chunk (one line for 30 s of
// talk; a second try usually gets it all). Returns the start of the first
// stretch of detected speech in [from, to) at least minGap long that no cue
// overlaps, or `to` if all the speech got text. Use cues as whisper timed them
// (after clipCuesToSpeech, before tidyCues shortens them for reading).
double firstMissedSpeech(const QList<Cue>& cues, const QList<QPair<double, double>>& speech,
                         double from, double to, double minGap = 3.0);

// When a sentence cut at a chunk boundary is transcribed again, whisper may
// repeat the last words of the cue before it. Strips a repeated run of 2–5
// words from the start of fresh's first cue (single words can be genuine).
void dropBoundaryRepeat(const QList<Cue>& existing, QList<Cue>& fresh, double from);

// Replaces any cues starting inside [from, to) with `fresh`, keeps time order.
void mergeCues(QList<Cue>& all, const QList<Cue>& fresh, double from, double to);

// Which parts of the media are transcribed (merged half-open intervals).
class Coverage {
public:
    void add(double from, double to);
    void clear() { m_spans.clear(); }
    bool isEmpty() const { return m_spans.isEmpty(); }
    // First moment at or after t that isn't covered.
    double nextGap(double t) const;
    // Start of the first covered span after t (or `limit` if none before it).
    double nextCovered(double t, double limit) const;
    const QList<QPair<double, double>>& spans() const { return m_spans; }

private:
    QList<QPair<double, double>> m_spans;
};

// "english" → "en", "greek" → "el"; "und" if unknown.
QString languageCodeForWhisperName(const QString& name);

} // namespace kp
