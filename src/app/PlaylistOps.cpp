// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/PlaylistOps.h"

#include <QCollator>
#include "app/NaturalCompare.h"
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QTextStream>
#include <algorithm>

namespace kp {

void applyPlaylistMove(QStringList& list, int from, int to) {
    // mpv semantics: take entry `from`, insert it before the entry that is at
    // index `to` (to == size → append).
    if (from < 0 || from >= list.size() || to < 0 || to > list.size() || from == to)
        return;
    const QString item = list.takeAt(from);
    list.insert(to > from ? to - 1 : to, item);
}

QList<QStringList> siblingLoadCommands(const QStringList& files, int index) {
    QList<QStringList> cmds;
    if (files.isEmpty() || index < 0 || index >= files.size())
        return cmds;
    const QString L = QStringLiteral("loadfile");
    cmds << QStringList{L, files.at(index), QStringLiteral("replace")};
    for (int i = 0; i < files.size(); ++i)
        if (i != index)
            cmds << QStringList{L, files.at(i), QStringLiteral("append")};
    // Now [opened, f0 … f(index-1), f(index+1) …]: move the opened entry in
    // front of f(index+1), i.e. back to position `index`.
    if (index > 0)
        cmds << QStringList{QStringLiteral("playlist-move"), QStringLiteral("0"),
                            QString::number(index + 1)};
    return cmds;
}

QList<QStringList> insertNextCommands(const QStringList& items, int pos, int count) {
    QList<QStringList> cmds;
    for (int j = 0; j < items.size(); ++j) {
        cmds << QStringList{QStringLiteral("loadfile"), items.at(j), QStringLiteral("append")};
        if (pos >= 0 && pos + 1 + j < count + j)   // not already in place
            cmds << QStringList{QStringLiteral("playlist-move"), QString::number(count + j),
                                QString::number(pos + 1 + j)};
    }
    return cmds;
}

QList<QPair<int, int>> movesToReorder(QStringList current, const QStringList& target) {
    QList<QPair<int, int>> moves;
    for (int i = 0; i < target.size(); ++i) {
        if (current.at(i) == target.at(i))
            continue;
        int from = -1;
        for (int j = i + 1; j < current.size(); ++j)
            if (current.at(j) == target.at(i)) { from = j; break; }
        if (from < 0)
            continue;   // not present (shouldn't happen) — skip safely
        moves.append({from, i});
        applyPlaylistMove(current, from, i);
    }
    return moves;
}

QStringList sortedPlaylist(const QStringList& files, SortKey key, bool descending) {
    QStringList out = files;
    const NaturalCompare natural;
    QCollator coll;                         // plain text (extension, folder)
    coll.setCaseSensitivity(Qt::CaseInsensitive);
    auto name = [&natural](const QString& a, const QString& b) {
        return natural(QFileInfo(a).fileName(), QFileInfo(b).fileName());
    };
    auto cmp = [&](const QString& a, const QString& b) -> int {
        const QFileInfo fa(a), fb(b);
        int c = 0;
        switch (key) {
        case SortKey::Name:
            break;
        case SortKey::Extension:
            c = coll.compare(fa.suffix(), fb.suffix());
            break;
        case SortKey::Size:
            c = fa.size() < fb.size() ? -1 : fa.size() > fb.size() ? 1 : 0;
            break;
        case SortKey::Date: {
            const QDateTime da = fa.lastModified(), db = fb.lastModified();
            c = da < db ? -1 : db < da ? 1 : 0;
            break;
        }
        case SortKey::Folder:
            c = coll.compare(fa.absolutePath(), fb.absolutePath());
            break;
        }
        return c != 0 ? c : name(a, b);
    };
    std::stable_sort(out.begin(), out.end(), [&](const QString& a, const QString& b) {
        return descending ? cmp(b, a) < 0 : cmp(a, b) < 0;
    });
    return out;
}

QList<int> trashRows(const QStringList& files, QList<int> selected, int current, bool useSelection) {
    QList<int> rows = useSelection ? selected : QList<int>{current};
    rows.erase(std::remove_if(rows.begin(), rows.end(), [&files](int r) {
                   return r < 0 || r >= files.size() || files.at(r).isEmpty()
                          || (files.at(r).contains(QStringLiteral("://"))
                              && !files.at(r).startsWith(QStringLiteral("file://")));
               }),
               rows.end());
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    return rows;
}

QList<int> reorderedRows(int count, QList<int> selected, int delta, QList<int>* newSelected) {
    QList<int> order;
    for (int i = 0; i < count; ++i)
        order << i;
    selected.erase(std::remove_if(selected.begin(), selected.end(),
                                  [count](int r) { return r < 0 || r >= count; }),
                   selected.end());
    std::sort(selected.begin(), selected.end());
    selected.erase(std::unique(selected.begin(), selected.end()), selected.end());
    auto isSel = [&selected](int row) { return std::binary_search(selected.begin(), selected.end(), row); };
    if (delta == kMoveToEnd) {
        QList<int> rest;
        for (int i = 0; i < count; ++i)
            if (!isSel(i))
                rest << i;
        order = rest + selected;
    } else if (delta < 0) {
        for (int pos = 1; pos < count; ++pos)
            if (isSel(order[pos]) && !isSel(order[pos - 1]))
                std::swap(order[pos], order[pos - 1]);
    } else if (delta > 0) {
        for (int pos = count - 2; pos >= 0; --pos)
            if (isSel(order[pos]) && !isSel(order[pos + 1]))
                std::swap(order[pos], order[pos + 1]);
    }
    if (newSelected) {
        newSelected->clear();
        for (int pos = 0; pos < count; ++pos)
            if (isSel(order[pos]))
                *newSelected << pos;
    }
    return order;
}

bool writeM3u(const QString& path, const QList<PlaylistEntry>& entries) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return false;
    QTextStream out(&f);
    out.setEncoding(QStringConverter::Utf8);
    out << "#EXTM3U\n";
    for (const PlaylistEntry& e : entries) {
        if (!e.title.isEmpty())
            out << "#EXTINF:-1," << e.title << '\n';
        out << e.file << '\n';
    }
    return out.status() == QTextStream::Ok;
}

} // namespace kp
