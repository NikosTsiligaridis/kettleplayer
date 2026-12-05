// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QStringList>

namespace kp {

// PotPlayer "When files opened" rule (Misc → When Files Opened):
//   SelectedOnly — queue just the opened file
//   Similar      — also queue similar files from its folder (same media type,
//                  names that look like the same series/batch)
//   AllInFolder  — queue every media file of the same type in the folder
enum class FolderMode { SelectedOnly = 0, Similar = 1, AllInFolder = 2 };

struct Siblings {
    QStringList files;   // natural-sorted ("ep2" before "ep10")
    int index = 0;       // position of the opened file within `files`
};

// Media category by extension: 'v' video, 'a' audio, 0 not media.
char mediaCategory(const QString& path);

// Are two file names "similar" (same series / camera batch)? Digits are
// ignored, so "Show S01E02" ~ "Show S01E10" and "DJI_0020_D" ~ "DJI_0031_D".
bool similarNames(const QString& a, const QString& b);

// Files to queue when `file` is opened under `mode`. Always contains `file`.
Siblings siblingsFor(const QString& file, FolderMode mode);

struct ExpandedItems {
    QStringList items;     // what goes into the playlist, in order
    QStringList skipped;   // given items that aren't video/audio (e.g. notes.txt)
    bool truncated = false;   // stopped at the file limit
};

// What to queue for dropped / opened items: video and audio files only.
// Folders add their media and their subfolders' (files first, natural
// order, hidden ones skipped); .m3u/.m3u8/.pls are unwrapped into their
// entries; .cue files and URLs pass through for the engine.
ExpandedItems expandForPlaylist(const QStringList& items);

} // namespace kp
