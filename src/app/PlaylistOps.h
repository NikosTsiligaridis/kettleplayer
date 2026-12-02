// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

namespace kp {

// Sequence of mpv `playlist-move <from> <to>` steps that turns `current` into
// `target` (same items, new order). mpv inserts the moved entry *before* <to>.
// Pure function so it can be unit-tested against a simulation of mpv.
QList<QPair<int, int>> movesToReorder(QStringList current, const QStringList& target);

// Apply one mpv-style playlist-move to a list (used by tests and the panel's
// local model).
void applyPlaylistMove(QStringList& list, int from, int to);

// mpv commands that load `files` with files[index] playing and the others in
// order around it. Uses only loadfile replace/append + playlist-move, which
// every libmpv has (loadfile's insert-at/insert-next need mpv 0.38; Ubuntu
// 24.04 ships 0.37).
QList<QStringList> siblingLoadCommands(const QStringList& files, int index);

// mpv commands that put `items` right after the playing entry (`pos`, -1 when
// none) of a playlist with `count` entries; without a playing entry they are
// appended. Same compatibility reason as above.
QList<QStringList> insertNextCommands(const QStringList& items, int pos, int count);

// PotPlayer's playlist sort keys (Ctrl+3…Ctrl+0). Ties keep name order; URLs
// sort by their text. Title sorts like Name (entries are titled by file name).
enum class SortKey { Name, Extension, Size, Date, Folder };
QStringList sortedPlaylist(const QStringList& files, SortKey key, bool descending = false);

// Selected rows moved one step (delta -1 up / +1 down) or to the end
// (delta == kMoveToEnd), selected rows keeping their order; unselected rows
// that block them stay put. Returns the new order as old row indices and
// stores where the selected rows ended up.
constexpr int kMoveToEnd = 1 << 30;

// Which playlist rows Shift+Del moves to the trash: the selection when
// useSelection, else the playing entry. Local files only (URLs are skipped),
// highest row first so they can be removed one by one.
QList<int> trashRows(const QStringList& files, QList<int> selected, int current, bool useSelection);
QList<int> reorderedRows(int count, QList<int> selected, int delta, QList<int>* newSelected);

struct PlaylistEntry { QString file; QString title; };
// Write an extended M3U (UTF-8). Returns false on I/O error.
bool writeM3u(const QString& path, const QList<PlaylistEntry>& entries);

} // namespace kp
