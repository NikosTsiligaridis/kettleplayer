// SPDX-License-Identifier: GPL-3.0-or-later
#include "subs/SubtitleSearch.h"

#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QtEndian>
#include <QUrl>
#include <algorithm>
#include <cstring>

namespace kp {

QString openSubtitlesHash(const QString& path, qint64* sizeOut) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const qint64 size = f.size();
    if (sizeOut) *sizeOut = size;
    quint64 hash = static_cast<quint64>(size);
    constexpr qint64 kChunk = 65536;
    auto addChunk = [&](qint64 offset) {
        if (!f.seek(offset)) return false;
        const QByteArray buf = f.read(std::min(kChunk, size - offset));
        const qsizetype words = buf.size() / 8;
        for (qsizetype i = 0; i < words; ++i) {
            quint64 w;
            std::memcpy(&w, buf.constData() + i * 8, 8);   // file bytes are little-endian
            hash += qFromLittleEndian(w);
        }
        return true;
    };
    if (!addChunk(0) || !addChunk(std::max<qint64>(0, size - kChunk)))
        return {};
    return QStringLiteral("%1").arg(hash, 16, 16, QLatin1Char('0'));
}

QString searchQueryFromFileName(const QString& fileName) {
    QString s = QFileInfo(fileName).completeBaseName();
    s.replace(QRegularExpression(QStringLiteral("[._]+")), QStringLiteral(" "));
    s.remove(QRegularExpression(QStringLiteral(R"(^\s*\[[^\]]*\]\s*)")));   // leading "[Group]"
    // Cut at the first release tag (resolution, source, codec, group bracket).
    static const QRegularExpression tag(QStringLiteral(
        R"(\b(2160p|1080p|1080i|720p|576p|480p|4k|uhd|hdr10?\+?|dv|bluray|blu ray|brrip|bdrip|)"
        R"(web dl|web-dl|webrip|web|hdtv|dvdrip|hdrip|x264|x265|h 264|h 265|h264|h265|hevc|)"
        R"(avc|aac|ac3|dts|ddp?5 1|atmos|remux|proper|repack|extended|unrated|imax)\b|\[)"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = tag.match(s);
    if (m.hasMatch() && m.capturedStart() > 0)
        s.truncate(m.capturedStart());
    s.remove(QRegularExpression(QStringLiteral(R"([\(\)\[\]])")));
    return s.simplified();
}

QString canonicalQuery(QList<QPair<QString, QString>> params) {
    std::sort(params.begin(), params.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    QStringList parts;
    for (const auto& [k, v] : params) {
        QByteArray enc = QUrl::toPercentEncoding(v.toLower(), QByteArray(", "));
        enc.replace(' ', '+');
        parts << k.toLower() + QLatin1Char('=') + QString::fromLatin1(enc);
    }
    return parts.join(QLatin1Char('&'));
}

QList<SubtitleResult> parseOpenSubtitlesSearch(const QByteArray& json, QString* error,
                                               bool fromHashSearch) {
    QList<SubtitleResult> out;
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = QStringLiteral("Unexpected reply from OpenSubtitles");
        return out;
    }
    const QJsonObject root = doc.object();
    if (!root.contains(QStringLiteral("data"))) {
        if (error) *error = root.value(QStringLiteral("message")).toString(
                       QStringLiteral("Unexpected reply from OpenSubtitles"));
        return out;
    }
    for (const QJsonValue& item : root.value(QStringLiteral("data")).toArray()) {
        const QJsonObject a = item.toObject().value(QStringLiteral("attributes")).toObject();
        const QJsonObject feat = a.value(QStringLiteral("feature_details")).toObject();
        QString title = feat.value(QStringLiteral("title")).toString();
        const int year = feat.value(QStringLiteral("year")).toInt();
        if (!title.isEmpty() && year > 0)
            title += QStringLiteral(" (%1)").arg(year);
        for (const QJsonValue& fv : a.value(QStringLiteral("files")).toArray()) {
            const QJsonObject f = fv.toObject();
            SubtitleResult r;
            r.provider = QStringLiteral("OpenSubtitles");
            r.fileId = QString::number(f.value(QStringLiteral("file_id")).toVariant().toLongLong());
            r.fileName = f.value(QStringLiteral("file_name")).toString();
            r.language = a.value(QStringLiteral("language")).toString();
            r.release = a.value(QStringLiteral("release")).toString();
            r.downloads = a.value(QStringLiteral("download_count")).toInt();
            r.hashMatch = a.value(QStringLiteral("moviehash_match")).toBool(fromHashSearch);
            r.title = title;
            if (r.fileId != QLatin1String("0"))
                out.append(r);
        }
    }
    sortSubtitleResults(out);
    return out;
}

void sortSubtitleResults(QList<SubtitleResult>& results) {
    std::stable_sort(results.begin(), results.end(), [](const SubtitleResult& x, const SubtitleResult& y) {
        if (x.hashMatch != y.hashMatch) return x.hashMatch;
        return x.downloads > y.downloads;
    });
}

QString subtitleExtFromName(const QString& serverFileName) {
    static const QStringList known{QStringLiteral("srt"), QStringLiteral("ass"), QStringLiteral("ssa"),
                                   QStringLiteral("vtt"), QStringLiteral("sub"), QStringLiteral("smi")};
    const QString ext = QFileInfo(serverFileName).suffix().toLower();
    return known.contains(ext) ? ext : QStringLiteral("srt");
}

QString subtitlePathFor(const QString& videoPath, const QString& language, const QString& ext) {
    const QFileInfo fi(videoPath);
    const QString lang = language.isEmpty() ? QStringLiteral("und") : language;
    return fi.absoluteDir().filePath(
        QStringLiteral("%1.%2.%3").arg(fi.completeBaseName(), lang, ext.isEmpty() ? QStringLiteral("srt") : ext));
}

bool sidecarLocation(const QString& videoPath, const QString& fallbackDir, QString* dirOut,
                     QString* baseOut, QString* error) {
    const QUrl url(videoPath);
    const bool local = url.scheme().isEmpty() || url.isLocalFile();
    const QString localPath = url.isLocalFile() ? url.toLocalFile() : videoPath;
    QString dir;
    QString base;
    if (local) {
        const QFileInfo fi(localPath);
        base = fi.completeBaseName();
        if (QFileInfo(fi.absolutePath()).isWritable())
            dir = fi.absolutePath();
    } else {
        // Only a name taken from a URL needs cleaning; a local video's own name is
        // valid on its filesystem, and must stay intact for subtitle auto-loading.
        base = QFileInfo(url.path()).completeBaseName();
        base.replace(QRegularExpression(QStringLiteral(R"([/\\:*?"<>|\x00-\x1f])")), QStringLiteral("_"));
    }
    if (base.isEmpty())
        base = QStringLiteral("subtitle");
    if (dir.isEmpty()) {
        dir = fallbackDir;
        if (!QDir().mkpath(dir)) {
            if (error) *error = QStringLiteral("Can't create %1").arg(dir);
            return false;
        }
    }
    *dirOut = dir;
    *baseOut = base;
    return true;
}

QString saveSubtitleFile(const QString& videoPath, const QString& language,
                         const QString& serverFileName, const QByteArray& data,
                         const QString& fallbackDir, QString* error) {
    const QString ext = subtitleExtFromName(serverFileName);
    const QString lang = language.isEmpty() ? QStringLiteral("und") : language.toLower();
    QString dir;
    QString base;
    if (!sidecarLocation(videoPath, fallbackDir, &dir, &base, error))
        return {};
    for (int n = 1; n < 100; ++n) {
        const QString name = n == 1 ? QStringLiteral("%1.%2.%3").arg(base, lang, ext)
                                    : QStringLiteral("%1.%2.%3.%4").arg(base, lang).arg(n).arg(ext);
        const QString path = QDir(dir).filePath(name);
        QFile existing(path);
        if (existing.exists()) {
            if (existing.open(QIODevice::ReadOnly) && existing.readAll() == data)
                return path;               // same subtitle downloaded before
            continue;
        }
        QSaveFile out(path);
        if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit()) {
            if (error) *error = QStringLiteral("Can't write %1").arg(path);
            return {};
        }
        return path;
    }
    if (error) *error = QStringLiteral("Too many subtitle files for this video");
    return {};
}

} // namespace kp
