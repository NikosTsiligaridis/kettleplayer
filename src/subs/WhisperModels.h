// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;
class QFile;
class QCryptographicHash;

namespace kp {

// Whisper speech models (ggml format, from the whisper.cpp project on
// Hugging Face). Size and SHA-256 pinned from the server on 2026-11-16, so a
// download is verified before it's used.
struct WhisperModel {
    QString id;        // "small"
    QString label;     // "Small — good balance"
    qint64 bytes;
    QString sha256;
    QString fileName;  // "ggml-small.bin"
    QUrl url;
};

const QList<WhisperModel>& whisperModels();            // speech models the user picks from
const WhisperModel* whisperModel(const QString& id);   // nullptr if unknown
// Silero voice-activity model: whisper skips silence (accurate cue starts, no
// text made up from silence or music). Always fetched with a speech model.
const WhisperModel& whisperVadModel();
QString whisperModelsDir();                            // ~/.local/share/KettlePlayer/KettlePlayer/whisper
QString whisperModelPath(const WhisperModel& model);
QString whisperModelPath(const QString& id);
bool whisperModelInstalled(const WhisperModel& model); // present with the expected size
bool whisperModelInstalled(const QString& id);
QString formatBytes(qint64 bytes);                     // "466 MB", "1.5 GB"

// Downloads a model to <path>.part, hashing as it goes; renamed into place
// only if size and SHA-256 match.
class ModelDownloader : public QObject {
    Q_OBJECT
public:
    explicit ModelDownloader(QObject* parent = nullptr);
    ~ModelDownloader() override;
    void start(const WhisperModel& model);
    void cancel();

signals:
    void progress(qint64 received, qint64 total);
    void finished(bool ok, const QString& error);   // not emitted after cancel()

private:
    void cleanup();
    QNetworkAccessManager* m_nam;
    QNetworkReply* m_reply = nullptr;
    QFile* m_file = nullptr;
    QCryptographicHash* m_hash = nullptr;
    WhisperModel m_model;
};

} // namespace kp
