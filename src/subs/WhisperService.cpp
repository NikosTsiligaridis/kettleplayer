// SPDX-License-Identifier: GPL-3.0-or-later
#include "subs/WhisperService.h"

#include "subs/SubtitleSearch.h"

#include <QDir>
#include <algorithm>
#include <QFile>
#include <QFileInfo>
#include <QHttpMultiPart>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <algorithm>

namespace kp {

namespace {
constexpr double kChunk = 30.0;        // whisper's own window
constexpr double kAhead = 300.0;       // stay at most 5 min ahead of playback
constexpr int kPollMs = 250;
constexpr int kPollMaxTries = 240;     // 60 s for the model to load
constexpr int kInferenceTimeoutMs = 300000;
} // namespace

WhisperService::WhisperService(QObject* parent)
    : QObject(parent), m_nam(new QNetworkAccessManager(this)), m_poll(new QTimer(this)) {
    m_poll->setInterval(kPollMs);
    connect(m_poll, &QTimer::timeout, this, &WhisperService::pollServer);
}

WhisperService::~WhisperService() { stop(); }

QString WhisperService::serverBinary() {
#ifdef KP_DEV_HOOKS
    const QString over = qEnvironmentVariable("KP_WHISPER_SERVER");   // test builds only
    if (!over.isEmpty())
        return QFileInfo(over).isExecutable() ? over : QString();
#endif
    return QStandardPaths::findExecutable(QStringLiteral("whisper-server"));
}

QString WhisperService::ffmpegBinary() {
    return QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
}

QString WhisperService::vadBinary() {
    const QString server = serverBinary();
    if (!server.isEmpty()) {
        const QFileInfo sibling(QFileInfo(server).dir(), QStringLiteral("whisper-vad-speech-segments"));
        if (sibling.isExecutable())
            return sibling.filePath();
    }
    return QStandardPaths::findExecutable(QStringLiteral("whisper-vad-speech-segments"));
}

void WhisperService::start(const Job& job, double position) {
    stop();
    m_job = job;
    m_running = true;
    m_position = position;
    m_language = job.language.isEmpty() ? QStringLiteral("auto") : job.language;
    m_languageCode = job.language;
    m_output.clear();
    m_cues.clear();
    m_coverage.clear();
    m_retried = false;
    m_announcedEnd = false;
    m_tmp = new QTemporaryDir;
    if (!m_tmp->isValid()) {
        fail(tr("Can't create a temporary folder"));
        return;
    }
    startServer();
}

void WhisperService::stop() {
    ++m_generation;
    m_running = false;
    m_serverReady = false;
    m_busy = false;
    m_poll->stop();
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
    }
    if (m_ffmpeg) {
        m_ffmpeg->disconnect(this);
        m_ffmpeg->kill();
        m_ffmpeg->waitForFinished(1000);
        m_ffmpeg->deleteLater();
        m_ffmpeg = nullptr;
    }
    if (m_server) {
        m_server->disconnect(this);
        m_server->terminate();
        if (!m_server->waitForFinished(2000))
            m_server->kill();
        m_server->waitForFinished(1000);
        m_server->deleteLater();
        m_server = nullptr;
    }
    delete m_tmp;
    m_tmp = nullptr;
}

void WhisperService::fail(const QString& error) {
    stop();
    emit failed(error);
}

void WhisperService::startServer() {
    const QString bin = serverBinary();
    if (bin.isEmpty()) {
        fail(tr("whisper-server is not installed"));
        return;
    }
    {   // a free local port (tiny race with other programs, retried by the user)
        QTcpServer probe;
        if (!probe.listen(QHostAddress::LocalHost, 0)) {
            fail(tr("No free local port for Whisper"));
            return;
        }
        m_port = probe.serverPort();
    }
    const int threads = std::clamp(QThread::idealThreadCount() / 2, 1, 8);
    m_serverLog.clear();
    m_gpu = false;
    m_server = new QProcess(this);
    m_server->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_server, &QProcess::readyRead, this, [this] {
        m_serverLog += QString::fromUtf8(m_server->readAll());
        if (m_serverLog.size() > 8000)
            m_serverLog = m_serverLog.right(6000);
    });
    connect(m_server, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            fail(tr("Can't start whisper-server"));
    });
    connect(m_server, &QProcess::finished, this, [this] {
        const QStringList lines = m_serverLog.trimmed().split(QLatin1Char('\n'));
        fail(tr("Whisper stopped unexpectedly: %1").arg(lines.mid(std::max<qsizetype>(0, lines.size() - 2)).join(QLatin1Char(' '))));
    });
    QStringList args{QStringLiteral("-m"), m_job.modelPath,
                     QStringLiteral("--host"), QStringLiteral("127.0.0.1"),
                     QStringLiteral("--port"), QString::number(m_port),
                     QStringLiteral("-t"), QString::number(threads),
                     QStringLiteral("-l"), m_language,
                     QStringLiteral("-nlp")};
    m_server->start(bin, args);
    m_pollTries = 0;
    m_poll->start();
}

void WhisperService::pollServer() {
    if (!m_running || m_serverReady)
        return;
    if (++m_pollTries > kPollMaxTries) {
        fail(tr("Whisper took too long to load the model"));
        return;
    }
    QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:%1/").arg(m_port)));
    req.setTransferTimeout(kPollMs * 2);
    QNetworkReply* r = m_nam->get(req);
    const int gen = m_generation;
    connect(r, &QNetworkReply::finished, this, [this, r, gen] {
        r->deleteLater();
        if (gen != m_generation || m_serverReady || !m_running)
            return;
        if (r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 0)
            return;                                 // not listening yet
        m_serverReady = true;
        m_poll->stop();
        // whisper.cpp logs which backend it picked ("using Vulkan0 backend" / "no GPU found").
        m_gpu = m_serverLog.contains(QLatin1String("whisper_backend_init_gpu: using"))
                && !m_serverLog.contains(QLatin1String("no GPU found"));
        emit status(m_gpu ? tr("Whisper: generating subtitles (GPU)…")
                          : tr("Whisper: generating subtitles (CPU)…"));
        pump();
    });
}

void WhisperService::setPlaybackPosition(double seconds) {
    m_position = seconds;
    pump();
}

void WhisperService::pump() {
    if (!m_running || !m_serverReady || m_busy)
        return;
    const double dur = m_job.duration;
    const double from = m_coverage.nextGap(std::max(0.0, m_position - 0.5));
    if (dur > 0 && from >= dur - 0.25) {
        if (!m_announcedEnd && !m_cues.isEmpty())
            emit status(tr("Whisper: subtitles ready to the end"));
        m_announcedEnd = true;
        return;
    }
    if (from - m_position > kAhead)
        return;                                     // far enough ahead; wait for playback
    double to = from + (m_retried ? kChunk / 2 : kChunk);
    if (dur > 0)
        to = std::min(to, dur);
    to = m_coverage.nextCovered(from, to);          // don't redo what's already there
    if (to - from < 0.5) {                          // sliver between two done spans
        m_coverage.add(from, to);
        QTimer::singleShot(0, this, &WhisperService::pump);
        return;
    }
    m_announcedEnd = false;
    extractChunk(from, to);
}

void WhisperService::extractChunk(double from, double to) {
    const QString ffmpeg = ffmpegBinary();
    if (ffmpeg.isEmpty()) {
        fail(tr("ffmpeg is not installed"));
        return;
    }
    m_busy = true;
    const QString wav = m_tmp->filePath(QStringLiteral("chunk.wav"));
    QFile::remove(wav);
    const QString map = m_job.audioStream >= 0 ? QStringLiteral("0:%1").arg(m_job.audioStream)
                                               : QStringLiteral("0:a:0");
    // ffmpeg reads names like "concat:a|b" or "subfile,…" as protocols: pin local
    // files to the file protocol so a file name can never pull in other files.
    const QUrl url(m_job.mediaPath);
    const QString input = url.isLocalFile()       ? QStringLiteral("file:") + url.toLocalFile()
                          : url.scheme().size() > 1 ? m_job.mediaPath
                                                    : QStringLiteral("file:") + QFileInfo(m_job.mediaPath).absoluteFilePath();
    m_ffmpeg = new QProcess(this);
    m_ffmpeg->setProcessChannelMode(QProcess::SeparateChannels);
    const int gen = m_generation;
    connect(m_ffmpeg, &QProcess::finished, this, [this, gen, from, to, wav](int code, QProcess::ExitStatus st) {
        if (gen != m_generation)
            return;
        const QString err = QString::fromUtf8(m_ffmpeg->readAllStandardError()).trimmed();
        m_ffmpeg->deleteLater();
        m_ffmpeg = nullptr;
        if (st != QProcess::NormalExit || code != 0 || QFileInfo(wav).size() < 1000) {
            fail(tr("Couldn't read the audio: %1").arg(err.section(QLatin1Char('\n'), -1)));
            return;
        }
        findSpeech(from, to);
    });
    connect(m_ffmpeg, &QProcess::errorOccurred, this, [this, gen](QProcess::ProcessError e) {
        if (gen == m_generation && e == QProcess::FailedToStart)   // no finished() follows
            fail(tr("Can't start ffmpeg"));
    });
    m_ffmpeg->start(ffmpeg, {QStringLiteral("-nostdin"), QStringLiteral("-v"), QStringLiteral("error"),
                             QStringLiteral("-y"),
                             QStringLiteral("-ss"), QString::number(from, 'f', 3),
                             QStringLiteral("-i"), input,
                             QStringLiteral("-t"), QString::number(to - from, 'f', 3),
                             QStringLiteral("-map"), map, QStringLiteral("-vn"),
                             QStringLiteral("-ac"), QStringLiteral("1"),
                             QStringLiteral("-ar"), QStringLiteral("16000"),
                             QStringLiteral("-c:a"), QStringLiteral("pcm_s16le"),
                             QStringLiteral("-f"), QStringLiteral("wav"), wav});
}

void WhisperService::findSpeech(double from, double to) {
    m_speech.clear();
    m_haveSpeech = false;
    const QString vad = vadBinary();
    if (vad.isEmpty() || m_job.vadModelPath.isEmpty()) {
        transcribe(from, to);                       // whisper's own timing only
        return;
    }
    m_ffmpeg = new QProcess(this);
    const int gen = m_generation;
    connect(m_ffmpeg, &QProcess::finished, this, [this, gen, from, to](int code, QProcess::ExitStatus st) {
        if (gen != m_generation)
            return;
        const QByteArray out = m_ffmpeg->readAllStandardOutput();
        m_ffmpeg->deleteLater();
        m_ffmpeg = nullptr;
        if (st == QProcess::NormalExit && code == 0 && out.contains("Detected")) {
            m_speech = parseVadSegments(out, from);
            m_haveSpeech = true;
        }
        transcribe(from, to);                       // a VAD hiccup only costs precision
    });
    connect(m_ffmpeg, &QProcess::errorOccurred, this, [this, gen, from, to](QProcess::ProcessError e) {
        if (gen != m_generation || e != QProcess::FailedToStart)
            return;                                 // no finished() follows a failed start
        m_ffmpeg->deleteLater();
        m_ffmpeg = nullptr;
        transcribe(from, to);
    });
    m_ffmpeg->start(vad, {QStringLiteral("-np"), QStringLiteral("-t"), QStringLiteral("2"),
                          QStringLiteral("-vm"), m_job.vadModelPath,
                          QStringLiteral("-f"), m_tmp->filePath(QStringLiteral("chunk.wav"))});
}

void WhisperService::transcribe(double from, double to) {
    auto* multi = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    auto field = [multi](const QString& name, const QByteArray& value) {
        QHttpPart p;
        p.setHeader(QNetworkRequest::ContentDispositionHeader,
                    QStringLiteral("form-data; name=\"%1\"").arg(name));
        p.setBody(value);
        multi->append(p);
    };
    field(QStringLiteral("response_format"), "verbose_json");
    field(QStringLiteral("language"), m_language.toUtf8());
    auto* file = new QFile(m_tmp->filePath(QStringLiteral("chunk.wav")), multi);
    if (!file->open(QIODevice::ReadOnly)) {
        delete multi;
        fail(tr("Can't read the audio chunk"));
        return;
    }
    QHttpPart audio;
    audio.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("audio/wav"));
    audio.setHeader(QNetworkRequest::ContentDispositionHeader,
                    QStringLiteral("form-data; name=\"file\"; filename=\"chunk.wav\""));
    audio.setBodyDevice(file);
    multi->append(audio);

    QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:%1/inference").arg(m_port)));
    req.setTransferTimeout(kInferenceTimeoutMs);
    QNetworkReply* reply = m_nam->post(req, multi);
    multi->setParent(reply);
    m_reply = reply;
    const int gen = m_generation;
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen, from, to] {
        reply->deleteLater();
        if (gen == m_generation)
            handleReply(reply, from, to);
    });
}

void WhisperService::handleReply(QNetworkReply* reply, double from, double to) {
    m_busy = false;
    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();
    if (reply->error() != QNetworkReply::NoError && httpStatus == 0) {
        fail(tr("Whisper didn't answer: %1").arg(reply->errorString()));
        return;
    }
    WhisperChunk chunk = parseWhisperReply(body, from, to);
    if (!chunk.ok) {
        fail(tr("Whisper failed: %1").arg(chunk.error));
        return;
    }
    if (m_languageCode.isEmpty() && !chunk.language.isEmpty()) {
        m_language = chunk.language;               // keep it fixed: no flip-flopping per chunk
        m_languageCode = languageCodeForWhisperName(chunk.language);
        QString name = chunk.language;
        if (!name.isEmpty()) name[0] = name[0].toUpper();
        emit status(tr("Whisper: %1 detected").arg(name));
    }
    const bool mediaEnds = m_job.duration > 0 && to >= m_job.duration - 0.25;
    if (m_haveSpeech)
        clipCuesToSpeech(chunk.cues, m_speech);
    double done = settleChunk(chunk.cues, from, to, mediaEnds);
    if (m_haveSpeech) {
        // Whisper skipped speech: redo from just before it. Right at the chunk
        // start that would barely move forward, so the chunk is re-run once
        // instead, shorter (whisper skips less on short audio, and its results
        // vary from run to run on rough audio anyway).
        constexpr double kMinProgress = 1.0;
        const double missed = firstMissedSpeech(chunk.cues, m_speech, from, done);
        if (missed < done) {
            if (missed - from >= kMinProgress) {
                done = missed - 0.25;
                chunk.cues.erase(std::remove_if(chunk.cues.begin(), chunk.cues.end(),
                                                [done](const Cue& c) { return c.start >= done; }),
                                 chunk.cues.end());
            } else if (!m_retried) {
                m_retried = true;
                QTimer::singleShot(0, this, &WhisperService::pump);   // same chunk again
                return;
            }
        }
    }
    m_retried = false;
    tidyCues(chunk.cues);
    dropBoundaryRepeat(m_cues, chunk.cues, from);
    mergeCues(m_cues, chunk.cues, from, done);
    m_coverage.add(from, done);
    if (!chunk.cues.isEmpty())
        writeOutput();
    QTimer::singleShot(0, this, &WhisperService::pump);
}

QString WhisperService::outputPathFor(const QString& languageCode) const {
    QString dir;
    QString base;
    if (!sidecarLocation(m_job.mediaPath, m_job.fallbackDir, &dir, &base))
        return {};
    const QString code = languageCode.isEmpty() ? QStringLiteral("und") : languageCode;
    return QDir(dir).filePath(QStringLiteral("%1.whisper.%2.srt").arg(base, code));
}

void WhisperService::writeOutput() {
    if (m_output.isEmpty())
        m_output = outputPathFor(m_languageCode);
    QSaveFile out(m_output);
    if (m_output.isEmpty() || !out.open(QIODevice::WriteOnly)
        || out.write(formatSrt(m_cues).toUtf8()) < 0 || !out.commit()) {
        fail(tr("Can't write the subtitle file %1").arg(m_output));
        return;
    }
    emit subtitlesUpdated(m_output, m_languageCode);
}

} // namespace kp
