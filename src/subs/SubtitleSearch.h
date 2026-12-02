// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

namespace kp {

// One downloadable subtitle file from an online source.
struct SubtitleResult {
    QString provider;      // "OpenSubtitles"
    QString fileId;        // provider's id for the download call
    QString language;      // ISO 639-1, e.g. "en", "el"
    QString release;       // release name the subtitle was made for
    QString fileName;
    QString title;         // feature title (+ year) if known
    int downloads = 0;
    bool hashMatch = false; // made for this exact file (movie-hash match)
};

// OpenSubtitles movie hash: file size + sum of the first and last 64 KiB as
// little-endian 64-bit words (wrapping), as 16 lower-case hex digits.
// Returns an empty string if the file can't be read.
QString openSubtitlesHash(const QString& path, qint64* sizeOut = nullptr);

// "The.Big.Show.S01E02.1080p.WEB-DL.x264-GRP.mkv" → "The Big Show S01E02".
QString searchQueryFromFileName(const QString& fileName);

// Canonical query string as the OpenSubtitles API wants it (otherwise it
// answers 301): keys sorted, lower-case, spaces as '+', other bytes %-encoded.
QString canonicalQuery(QList<QPair<QString, QString>> params);

// Parse a /subtitles search response into results (one per file), sorted.
// fromHashSearch: results of a moviehash-only search count as exact matches
// unless the reply says otherwise (moviehash_match).
QList<SubtitleResult> parseOpenSubtitlesSearch(const QByteArray& json, QString* error = nullptr,
                                               bool fromHashSearch = false);

// Hash matches first, then by download count.
void sortSubtitleResults(QList<SubtitleResult>& results);

// Extension from the server's file name, if it's a subtitle format we load; else "srt".
QString subtitleExtFromName(const QString& serverFileName);

// "<video dir>/<video base>.<lang>.srt"
QString subtitlePathFor(const QString& videoPath, const QString& language, const QString& ext);

// Where a subtitle for this video goes: the video's folder if it's a
// writable local folder, else fallbackDir (created). base = video's base name,
// made safe as a file name. False if no folder can be used.
bool sidecarLocation(const QString& videoPath, const QString& fallbackDir, QString* dir,
                     QString* base, QString* error = nullptr);

// Saves a downloaded subtitle as "<video base>.<lang>.<ext>" next to the video
// (so it auto-loads next time), or in fallbackDir if that folder isn't
// writable or the video isn't a local file. Never overwrites a different
// file: identical content is reused, otherwise ".2", ".3"… is added.
// Our own file name only — the server's name is used for the extension alone.
QString saveSubtitleFile(const QString& videoPath, const QString& language,
                         const QString& serverFileName, const QByteArray& data,
                         const QString& fallbackDir, QString* error = nullptr);

} // namespace kp
