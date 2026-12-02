// SPDX-License-Identifier: GPL-3.0-or-later
#include "subs/WhisperModels.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>

namespace kp {

namespace {
WhisperModel ggml(const QString& id, const QString& label, qint64 bytes, const char* sha) {
    const QString file = QStringLiteral("ggml-%1.bin").arg(id);
    return {id, label, bytes, QString::fromLatin1(sha), file,
            QUrl(QStringLiteral("https://huggingface.co/ggerganov/whisper.cpp/resolve/main/") + file)};
}
} // namespace

const QList<WhisperModel>& whisperModels() {
    static const QList<WhisperModel> models{
        ggml(QStringLiteral("tiny"), QObject::tr("Tiny — fastest, rough"), 77691713,
             "be07e048e1e599ad46341c8d2a135645097a538221678b7acdd1b1919c6e1b21"),
        ggml(QStringLiteral("base"), QObject::tr("Base — fast"), 147951465,
             "60ed5bc3dd14eea856493d334349b405782ddcaf0028d4b5df4088345fba2efe"),
        ggml(QStringLiteral("small"), QObject::tr("Small — good balance"), 487601967,
             "1be3a9b2063867b937e64e2ec7483364a79917e157fa98c5d94b5c1fffea987b"),
        ggml(QStringLiteral("large-v3-turbo-q5_0"), QObject::tr("Large turbo, compressed — best for its size"),
             574041195, "394221709cd5ad1f40c46e6031ca61bce88931e6e088c188294c6d5a55ffa7e2"),
        ggml(QStringLiteral("medium"), QObject::tr("Medium — accurate, slower"), 1533763059,
             "6c14d5adee5f86394037b4e4e8b59f1673b6cee10e3cf0b11bbdbee79c156208"),
        ggml(QStringLiteral("large-v3-turbo"), QObject::tr("Large turbo — most accurate"), 1624555275,
             "1fc70f774d38eb169993ac391eea357ef47c88757ef72ee5943879b7e8e2bc69"),
    };
    return models;
}

const WhisperModel& whisperVadModel() {
    static const WhisperModel vad{
        QStringLiteral("silero-v5.1.2"), QObject::tr("Voice activity detection"), 885098,
        QStringLiteral("29940d98d42b91fbd05ce489f3ecf7c72f0a42f027e4875919a28fb4c04ea2cf"),
        QStringLiteral("ggml-silero-v5.1.2.bin"),
        QUrl(QStringLiteral("https://huggingface.co/ggml-org/whisper-vad/resolve/main/ggml-silero-v5.1.2.bin"))};
    return vad;
}

const WhisperModel* whisperModel(const QString& id) {
    for (const WhisperModel& m : whisperModels())
        if (m.id == id)
            return &m;
    return nullptr;
}

QString whisperModelsDir() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
        .filePath(QStringLiteral("whisper"));
}

QString whisperModelPath(const WhisperModel& model) {
    return QDir(whisperModelsDir()).filePath(model.fileName);
}

QString whisperModelPath(const QString& id) {
    const WhisperModel* m = whisperModel(id);
    return m ? whisperModelPath(*m) : QString();
}

bool whisperModelInstalled(const WhisperModel& model) {
    const QFileInfo fi(whisperModelPath(model));
    return fi.isFile() && fi.size() == model.bytes;
}

bool whisperModelInstalled(const QString& id) {
    const WhisperModel* m = whisperModel(id);
    return m && whisperModelInstalled(*m);
}

QString formatBytes(qint64 bytes) {
    if (bytes >= 1000LL * 1000 * 1000)
        return QStringLiteral("%1 GB").arg(bytes / 1e9, 0, 'f', 1);
    return QStringLiteral("%1 MB").arg(qRound64(bytes / 1e6));
}

// ---------------------------------------------------------------------------

ModelDownloader::ModelDownloader(QObject* parent)
    : QObject(parent), m_nam(new QNetworkAccessManager(this)) {}

ModelDownloader::~ModelDownloader() { cancel(); }

void ModelDownloader::cleanup() {
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    if (m_file) {
        m_file->close();
        m_file->remove();               // the .part file
        delete m_file;
        m_file = nullptr;
    }
    delete m_hash;
    m_hash = nullptr;
}

void ModelDownloader::cancel() { cleanup(); }

void ModelDownloader::start(const WhisperModel& model) {
    cleanup();
    m_model = model;
    const QString dest = whisperModelPath(model);
    if (!QDir().mkpath(QFileInfo(dest).absolutePath())) {
        emit finished(false, tr("Can't create %1").arg(QFileInfo(dest).absolutePath()));
        return;
    }
    m_file = new QFile(dest + QStringLiteral(".part"));
    if (!m_file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        const QString err = tr("Can't write %1").arg(m_file->fileName());
        cleanup();
        emit finished(false, err);
        return;
    }
    m_hash = new QCryptographicHash(QCryptographicHash::Sha256);

    QNetworkRequest req(model.url);
    req.setRawHeader("User-Agent", QByteArrayLiteral("KettlePlayer/" KP_VERSION));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(30000);      // aborts only if nothing arrives for 30 s
    m_reply = m_nam->get(req);
    connect(m_reply, &QNetworkReply::readyRead, this, [this] {
        const QByteArray chunk = m_reply->readAll();
        m_hash->addData(chunk);
        if (m_file->write(chunk) != chunk.size()) {
            cleanup();
            emit finished(false, tr("Writing the model failed (disk full?)"));
        }
    });
    connect(m_reply, &QNetworkReply::downloadProgress, this, [this](qint64 got, qint64 total) {
        emit progress(got, total > 0 ? total : m_model.bytes);
    });
    connect(m_reply, &QNetworkReply::finished, this, [this] {
        if (!m_reply)
            return;
        if (m_reply->error() != QNetworkReply::NoError) {
            const QString err = tr("Download failed: %1").arg(m_reply->errorString());
            cleanup();
            emit finished(false, err);
            return;
        }
        const QByteArray rest = m_reply->readAll();
        m_hash->addData(rest);
        m_file->write(rest);
        m_file->flush();
        const qint64 size = m_file->size();
        const QString sha = QString::fromLatin1(m_hash->result().toHex());
        if (size != m_model.bytes || sha != m_model.sha256) {
            cleanup();
            emit finished(false, tr("The downloaded model failed verification (size or checksum). Nothing was kept."));
            return;
        }
        m_file->close();
        const QString dest = whisperModelPath(m_model);
        QFile::remove(dest);
        const bool ok = m_file->rename(dest);
        delete m_file;
        m_file = nullptr;
        delete m_hash;
        m_hash = nullptr;
        m_reply->deleteLater();
        m_reply = nullptr;
        emit finished(ok, ok ? QString() : tr("Can't move the model into place"));
    });
}

} // namespace kp
