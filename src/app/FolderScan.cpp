// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/FolderScan.h"

#include "app/NaturalCompare.h"
#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <algorithm>

namespace kp {

char mediaCategory(const QString& path) {
    static const QSet<QString> video = {
        "mkv", "mp4", "m4v", "avi", "webm", "mov", "ts", "m2ts", "mts", "flv", "wmv",
        "mpg", "mpeg", "vob", "ogv", "3gp", "rmvb", "rm", "asf", "divx", "f4v", "hevc"};
    static const QSet<QString> audio = {
        "mp3", "flac", "opus", "ogg", "oga", "wav", "m4a", "aac", "wma", "ape", "wv",
        "alac", "aiff", "aif", "mka", "dsf", "dff", "tta", "mpc", "ac3", "dts"};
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

} // namespace kp
