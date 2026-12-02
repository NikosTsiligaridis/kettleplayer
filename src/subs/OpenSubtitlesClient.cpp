// SPDX-License-Identifier: GPL-3.0-or-later
#include "subs/OpenSubtitlesClient.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>
#include <QUrl>

namespace kp {

namespace {
#ifdef KP_DEV_HOOKS
// Test builds: KP_OPENSUBTITLES_BASE=http://127.0.0.1:<port>/api/v1 points at a local mock.
const QString kBase = qEnvironmentVariableIsSet("KP_OPENSUBTITLES_BASE")
                          ? qEnvironmentVariable("KP_OPENSUBTITLES_BASE")
                          : QStringLiteral("https://api.opensubtitles.com/api/v1");
#else
const QString kBase = QStringLiteral("https://api.opensubtitles.com/api/v1");
#endif
constexpr int kTimeoutMs = 20000;
constexpr qint64 kMaxSubtitleBytes = 10 * 1024 * 1024;

QByteArray userAgent() {
    return QByteArrayLiteral("KettlePlayer v" KP_VERSION);
}
} // namespace

OpenSubtitlesClient::OpenSubtitlesClient(QObject* parent)
    : QObject(parent), m_nam(new QNetworkAccessManager(this)) {}

QNetworkReply* OpenSubtitlesClient::get(const QString& pathAndQuery) {
    QNetworkRequest req(QUrl(kBase + pathAndQuery));
    req.setRawHeader("Api-Key", m_key.toUtf8());
    req.setRawHeader("User-Agent", userAgent());
    req.setRawHeader("Accept", "application/json");
    req.setTransferTimeout(kTimeoutMs);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    return m_nam->get(req);
}

void OpenSubtitlesClient::cancel() {
    ++m_generation;
    m_pendingParts = 0;
    m_results.clear();
    m_firstError.clear();
}

void OpenSubtitlesClient::search(const QString& query, const QString& movieHash,
                                 const QStringList& languages) {
    cancel();
    if (!hasKey()) {
        emit searchFinished({}, tr("No OpenSubtitles API key set."));
        return;
    }
    QStringList langs;
    for (const QString& l : languages)
        if (!l.trimmed().isEmpty()) langs << l.trimmed().toLower();
    langs.sort();
    langs.removeDuplicates();

    QList<QPair<QString, bool>> parts;   // (query string, is hash search)
    auto withLangs = [&](QList<QPair<QString, QString>> p) {
        if (!langs.isEmpty()) p.append({QStringLiteral("languages"), langs.join(QLatin1Char(','))});
        return canonicalQuery(p);
    };
    if (!movieHash.isEmpty())
        parts.append({withLangs({{QStringLiteral("moviehash"), movieHash}}), true});
    if (!query.trimmed().isEmpty())
        parts.append({withLangs({{QStringLiteral("query"), query.trimmed()}}), false});
    if (parts.isEmpty()) {
        emit searchFinished({}, tr("Nothing to search for."));
        return;
    }
    m_pendingParts = int(parts.size());
    const int gen = m_generation;
    for (const auto& [q, hash] : parts) {
        QNetworkReply* reply = get(QStringLiteral("/subtitles?") + q);
        connect(reply, &QNetworkReply::finished, this, [this, reply, gen, hash = hash] {
            reply->deleteLater();
            if (gen == m_generation)
                finishSearchPart(reply, hash);
        });
    }
}

void OpenSubtitlesClient::finishSearchPart(QNetworkReply* reply, bool hashSearch) {
    const QByteArray body = reply->readAll();
    QString err = errorFor(reply, body, false);
    if (err.isEmpty()) {
        QList<SubtitleResult> part = parseOpenSubtitlesSearch(body, &err, hashSearch);
        QSet<QString> have;
        for (const SubtitleResult& r : m_results) have.insert(r.fileId);
        for (const SubtitleResult& r : part) {
            if (have.contains(r.fileId)) {
                // Seen by name already: keep the hash-match mark from this part.
                for (SubtitleResult& e : m_results)
                    if (e.fileId == r.fileId) e.hashMatch = e.hashMatch || r.hashMatch;
            } else {
                m_results.append(r);
            }
        }
    }
    if (!err.isEmpty() && m_firstError.isEmpty())
        m_firstError = err;
    if (--m_pendingParts > 0)
        return;
    sortSubtitleResults(m_results);
    const QList<SubtitleResult> results = m_results;
    // An error only matters if nothing came back at all.
    const QString error = results.isEmpty() ? m_firstError : QString();
    m_results.clear();
    m_firstError.clear();
    emit searchFinished(results, error);
}

void OpenSubtitlesClient::download(const SubtitleResult& result) {
    cancel();
    if (!hasKey()) {
        emit downloadFinished({}, {}, tr("No OpenSubtitles API key set."), -1, {});
        return;
    }
    // As OpenSubtitles' own client does it: file_id as a query parameter, empty body.
    QNetworkRequest req(QUrl(kBase + QStringLiteral("/download?") +
                             canonicalQuery({{QStringLiteral("file_id"), result.fileId}})));
    req.setRawHeader("Api-Key", m_key.toUtf8());
    req.setRawHeader("User-Agent", userAgent());
    req.setRawHeader("Accept", "application/json");
    req.setTransferTimeout(kTimeoutMs);
    QNetworkReply* reply = m_nam->post(req, QByteArray());
    const int gen = m_generation;
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen] {
        reply->deleteLater();
        if (gen != m_generation)
            return;
        const QByteArray body = reply->readAll();
        const QJsonObject o = QJsonDocument::fromJson(body).object();
        const int remaining = o.contains(QStringLiteral("remaining"))
                                  ? o.value(QStringLiteral("remaining")).toInt() : -1;
        const QString reset = o.value(QStringLiteral("reset_time")).toString();
        const QString err = errorFor(reply, body, true);
        const QUrl link(o.value(QStringLiteral("link")).toString());
        // The file link must be as secure as the API itself (https in production).
        if (!err.isEmpty() || !link.isValid() || link.scheme() != QUrl(kBase).scheme()) {
            emit downloadFinished({}, {}, err.isEmpty() ? tr("OpenSubtitles gave no download link.") : err,
                                  remaining, reset);
            return;
        }
        const QString fileName = o.value(QStringLiteral("file_name")).toString();
        // The link is on their file host: no API key sent there.
        QNetworkRequest fileReq(link);
        fileReq.setRawHeader("User-Agent", userAgent());
        fileReq.setTransferTimeout(kTimeoutMs);
        fileReq.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             QNetworkRequest::NoLessSafeRedirectPolicy);
        QNetworkReply* file = m_nam->get(fileReq);
        connect(file, &QNetworkReply::downloadProgress, file, [file](qint64 got, qint64 total) {
            if (got > kMaxSubtitleBytes || total > kMaxSubtitleBytes)
                file->abort();
        });
        connect(file, &QNetworkReply::finished, this, [this, file, gen, fileName, remaining, reset] {
            file->deleteLater();
            if (gen != m_generation)
                return;
            if (file->error() != QNetworkReply::NoError) {
                emit downloadFinished({}, {}, file->error() == QNetworkReply::OperationCanceledError
                                                  ? tr("The subtitle file is too large.")
                                                  : tr("Download failed: %1").arg(file->errorString()),
                                      remaining, reset);
                return;
            }
            emit downloadFinished(file->readAll(), fileName, {}, remaining, reset);
        });
    });
}

QString OpenSubtitlesClient::errorFor(QNetworkReply* reply, const QByteArray& body, bool downloading) {
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status >= 200 && status < 300)
        return {};
    const QString serverMsg = QJsonDocument::fromJson(body).object()
                                  .value(QStringLiteral("message")).toString();
    switch (status) {
    case 401:
        return tr("OpenSubtitles rejected the API key. Check it in Preferences → Subtitles.");
    case 403:
        return tr("OpenSubtitles refused the request (API key invalid or rate-limited). "
                  "Check the key in Preferences → Subtitles, or try again later.");
    case 406:
    case 429:
        if (downloading)
            return serverMsg.isEmpty() ? tr("Daily download limit reached.") : serverMsg;
        return tr("Too many requests — wait a moment and try again.");
    case 503:
        return tr("OpenSubtitles is temporarily unavailable. Try again later.");
    case 0:
        if (reply->error() == QNetworkReply::OperationCanceledError)
            return tr("OpenSubtitles did not answer in time.");
        return tr("Couldn't reach OpenSubtitles: %1").arg(reply->errorString());
    default:
        return serverMsg.isEmpty() ? tr("OpenSubtitles error (HTTP %1).").arg(status) : serverMsg;
    }
}

} // namespace kp
