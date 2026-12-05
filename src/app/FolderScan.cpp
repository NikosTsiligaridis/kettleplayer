// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/FolderScan.h"

#include "app/NaturalCompare.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QStringDecoder>
#include <QUrl>
#include <algorithm>
#include <map>

namespace kp {

char mediaCategory(const QString& path) {
    static const QSet<QString> video = {
        "mkv", "mp4", "m4v", "avi", "webm", "mov", "ts", "m2ts", "mts", "flv", "wmv",
        "mpg", "mpeg", "vob", "ogv", "3gp", "rmvb", "rm", "asf", "divx", "f4v", "hevc",
        "3g2", "m2v", "mxf", "ogm", "mk3d", "h264", "264", "265", "av1", "ivf", "y4m"};
    static const QSet<QString> audio = {
        "mp3", "flac", "opus", "ogg", "oga", "wav", "m4a", "aac", "wma", "ape", "wv",
        "alac", "aiff", "aif", "mka", "dsf", "dff", "tta", "mpc", "ac3", "dts",
        "eac3", "mp2", "mp1", "m4b", "spx", "caf", "tak", "thd", "au", "amr"};
    const QString ext = QFileInfo(path).suffix().toLower();
    if (video.contains(ext)) return 'v';
    if (audio.contains(ext)) return 'a';
    return 0;
}

// Name with digits removed and case folded: the "shape" of a series/batch.
static QString stem(const QString& fileName) {
    QString base = QFileInfo(fileName).completeBaseName().toLower();
    QString out;
    out.reserve(base.size());
    for (QChar c : base)
        if (!c.isDigit())
            out.append(c);
    return out;
}

bool similarNames(const QString& a, const QString& b) {
    const QString sa = stem(a), sb = stem(b);
    if (sa == sb)
        return true;
    // Same leading text (e.g. "Show Name - " + different episode titles).
    const int n = std::min(sa.size(), sb.size());
    int common = 0;
    while (common < n && sa[common] == sb[common])
        ++common;
    return common >= 8 && common >= n / 2;
}

Siblings siblingsFor(const QString& file, FolderMode mode) {
    const QFileInfo fi(file);
    Siblings s{{fi.absoluteFilePath()}, 0};
    const char cat = mediaCategory(file);
    if (mode == FolderMode::SelectedOnly || !fi.isFile() || cat == 0)
        return s;

    const QFileInfoList entries =
        fi.absoluteDir().entryInfoList(QDir::Files | QDir::Readable, QDir::NoSort);
    QStringList picked;
    for (const QFileInfo& e : entries) {
        if (mediaCategory(e.fileName()) != cat)
            continue;
        if (mode == FolderMode::Similar && e.fileName() != fi.fileName()
            && !similarNames(e.fileName(), fi.fileName()))
            continue;
        picked << e.absoluteFilePath();
    }
    if (!picked.contains(fi.absoluteFilePath()))
        picked << fi.absoluteFilePath();

    const NaturalCompare natural;           // "ep2" < "ep10"
    std::sort(picked.begin(), picked.end(),
              [&natural](const QString& x, const QString& y) { return natural.less(x, y); });

    s.files = picked;
    s.index = static_cast<int>(picked.indexOf(fi.absoluteFilePath()));
    return s;
}

// ---- Expanding opened / dropped items -----------------------------------------

namespace {

constexpr int kMaxFiles = 10000;      // a drop of "/" must not hang the UI
constexpr int kMaxDirDepth = 32;
constexpr int kMaxPlaylistDepth = 4;  // playlists listing playlists

bool isUrl(const QString& s) {
    static const QRegularExpression scheme(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]*://"));
    return scheme.match(s).hasMatch();
}

QString readText(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 8 * 1024 * 1024)
        return {};
    const QByteArray raw = f.readAll();
    QStringDecoder utf8(QStringDecoder::Utf8);   // also strips a BOM
    const QString text = utf8(raw);
    return utf8.hasError() ? QString::fromLatin1(raw) : text;   // old Windows m3u
}

// Entries of an .m3u/.m3u8/.pls, in order, as written (not yet resolved).
QStringList playlistEntries(const QString& path, const QString& ext) {
    const QString text = readText(path);
    QStringList out;
    if (ext == QLatin1String("pls")) {
        std::map<int, QString> files;            // FileN=..., ordered by N
        static const QRegularExpression re(QStringLiteral("^File(\\d+)=(.*)$"),
                                           QRegularExpression::CaseInsensitiveOption);
        for (const QString& line : text.split(QLatin1Char('\n'))) {
            const auto m = re.match(line.trimmed());
            if (m.hasMatch())
                files[m.captured(1).toInt()] = m.captured(2).trimmed();
        }
        for (const auto& [n, f] : files)
            out << f;
        return out;
    }
    for (const QString& raw : text.split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (!line.isEmpty() && !line.startsWith(QLatin1Char('#')))
            out << line;
    }
    return out;
}

struct Expander {
    ExpandedItems result;
    QSet<QString> visitedDirs;   // canonical paths: no symlink loops

    bool full() {
        if (result.items.size() < kMaxFiles)
            return false;
        result.truncated = true;
        return true;
    }

    void scanDir(const QString& dir, int depth) {
        const QString canon = QFileInfo(dir).canonicalFilePath();
        if (depth > kMaxDirDepth || canon.isEmpty() || visitedDirs.contains(canon))
            return;
        visitedDirs.insert(canon);
        const QDir d(dir);
        const NaturalCompare natural;
        const auto byName = [&natural](const QFileInfo& a, const QFileInfo& b) {
            return natural.less(a.fileName(), b.fileName());
        };
        QFileInfoList files = d.entryInfoList(QDir::Files | QDir::Readable, QDir::NoSort);
        std::sort(files.begin(), files.end(), byName);
        for (const QFileInfo& f : files) {
            // Playlist and .cue files are skipped here: they list files of
            // the same folder, which would then play twice.
            if (mediaCategory(f.fileName()) == 0)
                continue;
            if (full())
                return;
            result.items << f.absoluteFilePath();
        }
        QFileInfoList dirs = d.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable,
                                             QDir::NoSort);
        std::sort(dirs.begin(), dirs.end(), byName);
        for (const QFileInfo& sub : dirs) {
            if (full())
                return;
            scanDir(sub.absoluteFilePath(), depth + 1);
        }
    }

    // `base` resolves relative paths (playlist entries); top-level items are
    // the ones the user picked, and only those are reported when skipped.
    void add(QString item, const QString& base, int playlistDepth, bool topLevel) {
        item = item.trimmed();
        if (item.isEmpty() || full())
            return;
        if (item.startsWith(QLatin1String("file://"), Qt::CaseInsensitive))
            item = QUrl(item).toLocalFile();
        else if (isUrl(item)) {
            result.items << item;
            return;
        }
        if (!base.isEmpty() && QDir::isRelativePath(item)) {
            item.replace(QLatin1Char('\\'), QLatin1Char('/'));   // Windows-made playlists
            item = QDir(base).absoluteFilePath(item);
        }
        const QFileInfo fi(item);
        if (fi.isDir()) {
            scanDir(fi.absoluteFilePath(), 0);
            return;
        }
        const QString ext = fi.suffix().toLower();
        if (ext == QLatin1String("m3u") || ext == QLatin1String("m3u8")
            || ext == QLatin1String("pls")) {
            if (fi.isFile() && playlistDepth < kMaxPlaylistDepth) {
                for (const QString& e : playlistEntries(fi.absoluteFilePath(), ext))
                    add(e, fi.absolutePath(), playlistDepth + 1, false);
                return;
            }
        } else if (mediaCategory(item) != 0 || ext == QLatin1String("cue")) {
            result.items << fi.absoluteFilePath();   // missing files too: the playlist shows them
            return;
        }
        if (topLevel)
            result.skipped << item;
    }
};

} // namespace

ExpandedItems expandForPlaylist(const QStringList& items) {
    Expander x;
    for (const QString& item : items)
        x.add(item, QString(), 0, true);
    return x.result;
}

} // namespace kp
