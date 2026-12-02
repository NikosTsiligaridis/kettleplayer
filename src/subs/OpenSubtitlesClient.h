// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "subs/SubtitleSearch.h"

#include <QObject>
#include <QPointer>

class QNetworkAccessManager;
class QNetworkReply;

namespace kp {

// OpenSubtitles.com REST client. Every call needs the user's API key
// (Preferences → Subtitles); without one nothing is sent. Login is optional
// on their side and not used: downloads count against the key/IP quota.
class OpenSubtitlesClient : public QObject {
    Q_OBJECT
public:
    explicit OpenSubtitlesClient(QObject* parent = nullptr);

    void setApiKey(const QString& key) { m_key = key.trimmed(); }
    bool hasKey() const { return !m_key.isEmpty(); }

    // By movie hash (exact release, if given) and by name, merged.
    void search(const QString& query, const QString& movieHash, const QStringList& languages);
    // Asks for a download link, then fetches the file (capped at 10 MB).
    void download(const SubtitleResult& result);
    void cancel();   // drops any request in flight; no signal follows

signals:
    void searchFinished(const QList<kp::SubtitleResult>& results, const QString& error);
    // remaining: downloads left today (-1 if unknown); resetTime as the server words it.
    void downloadFinished(const QByteArray& data, const QString& fileName, const QString& error,
                          int remaining, const QString& resetTime);

private:
    QNetworkReply* get(const QString& pathAndQuery);
    void finishSearchPart(QNetworkReply* reply, bool hashSearch);
    static QString errorFor(QNetworkReply* reply, const QByteArray& body, bool downloading);

    QNetworkAccessManager* m_nam;
    QString m_key;
    int m_generation = 0;          // bumps on every new request / cancel; stale replies ignored
    int m_pendingParts = 0;
    QList<SubtitleResult> m_results;
    QString m_firstError;
};

} // namespace kp
