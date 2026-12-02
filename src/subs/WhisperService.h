// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "subs/SrtCues.h"

#include <QObject>
#include <QPointer>
#include <QStringList>

class QNetworkAccessManager;
class QNetworkReply;
class QProcess;
class QTemporaryDir;
class QTimer;

namespace kp {

// Generates subtitles from speech while the video plays.
// Runs Ubuntu's whisper.cpp `whisper-server` (model loaded once, GPU via
// Vulkan when available) and `ffmpeg` as separate processes: a crash there
// can't take the player down. Audio is cut into 30 s chunks from the playback
// position onwards, up to a few minutes ahead; each chunk's cues are merged
// into <video>.whisper.<lang>.srt, which the player reloads.
class WhisperService : public QObject {
    Q_OBJECT
public:
    struct Job {
        QString mediaPath;        // local file or URL ffmpeg can read
        int audioStream = -1;     // ffmpeg stream index of the selected audio track (-1: first)
        double duration = 0;      // seconds; 0 = unknown
        QString modelPath;
        QString vadModelPath;     // Silero model; empty = cues not fitted to speech
        QString language;         // whisper code ("en") or empty = auto-detect
        QString fallbackDir;      // where to write if the video's folder isn't writable
    };

    explicit WhisperService(QObject* parent = nullptr);
    ~WhisperService() override;

    // Empty if not installed (test builds: KP_WHISPER_SERVER overrides).
    static QString serverBinary();
    static QString ffmpegBinary();
    static QString vadBinary();      // whisper-vad-speech-segments next to the server

    bool isRunning() const { return m_running; }
    QString mediaPath() const { return m_job.mediaPath; }
    void start(const Job& job, double position);
    void stop();                                // quiet: no signals
    void setPlaybackPosition(double seconds);   // drives where the next chunk starts

signals:
    void subtitlesUpdated(const QString& path, const QString& languageCode);
    void status(const QString& message);        // worth an OSD line
    void failed(const QString& error);          // job ended with an error

private:
    void startServer();
    void pollServer();
    void pump();
    void extractChunk(double from, double to);
    void findSpeech(double from, double to);
    void transcribe(double from, double to);
    void handleReply(QNetworkReply* reply, double from, double to);
    void writeOutput();
    void fail(const QString& error);
    QString outputPathFor(const QString& languageCode) const;

    Job m_job;
    bool m_running = false;
    bool m_serverReady = false;
    bool m_busy = false;
    bool m_announcedEnd = false;
    int m_generation = 0;
    int m_port = 0;
    int m_pollTries = 0;
    double m_position = 0;
    QString m_language;        // whisper's name once known ("english"), else job.language/"auto"
    QString m_languageCode;
    QString m_output;
    QString m_serverLog;       // tail of whisper-server output, for error messages
    bool m_gpu = false;
    Coverage m_coverage;
    QList<Cue> m_cues;
    QList<QPair<double, double>> m_speech;   // in the current chunk
    bool m_haveSpeech = false;
    bool m_retried = false;      // this chunk was already re-run once for skipped speech

    QProcess* m_server = nullptr;
    QProcess* m_ffmpeg = nullptr;   // also runs the VAD step (one helper at a time)
    QPointer<QNetworkReply> m_reply;
    QNetworkAccessManager* m_nam;
    QTemporaryDir* m_tmp = nullptr;
    QTimer* m_poll;
};

} // namespace kp
