// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/PlaylistPanel.h"
#include "engine/MpvWidget.h"
#include "engine/PlayerController.h"
#include "ui/GlyphButton.h"
#include "app/PlaylistOps.h"

#include <QMenu>
#include <QKeyEvent>
#include <QDesktopServices>
#include <QMessageBox>

#include <QListWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QToolButton>
#include <QWidget>
#include <QFileDialog>
#include <QInputDialog>
#include <QLineEdit>
#include <QStandardPaths>
#include <QFileInfo>
#include <QUrl>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

namespace kp {

PlaylistPanel::PlaylistPanel(MpvWidget* mpv, PlayerController* player, QWidget* parent)
    : QDockWidget(tr("Playlist"), parent), m_mpv(mpv), m_player(player) {
    setObjectName(QStringLiteral("PlaylistPanel"));
    setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable |
                QDockWidget::DockWidgetFloatable);

    auto* root = new QWidget(this);
    auto* lay = new QVBoxLayout(root);
    lay->setContentsMargins(4, 4, 4, 4);
    lay->setSpacing(4);

    m_list = new QListWidget(root);
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setAlternatingRowColors(true);
    lay->addWidget(m_list, 1);

    auto* bar = new QHBoxLayout();
    bar->setSpacing(0);
    auto mkBtn = [&](Glyph g, const QString& tip, auto slot) {
        auto* b = new GlyphButton(g, GlyphButton::Style::Glyph, root);
        b->setFixedSize(28, 26);
        b->setGlyphSize(13);
        b->setToolTip(tip);
        connect(b, &QAbstractButton::clicked, this, slot);
        bar->addWidget(b);
        return b;
    };
    mkBtn(Glyph::Add, tr("Add file(s)"), [this] { addFiles(); });
    mkBtn(Glyph::Folder, tr("Add folder"), [this] { addFolder(); });
    mkBtn(Glyph::Link, tr("Add URL"), [this] { addUrl(); });
    bar->addSpacing(10);
    m_repeatBtn = mkBtn(Glyph::Repeat, tr("Repeat: off"), [this] { m_player->cycleRepeat(); });
    m_shuffleBtn = mkBtn(Glyph::Shuffle, tr("Shuffle"),
                         [this] { m_player->setShuffle(!m_player->shuffle()); });
    m_shuffleBtn->setCheckable(true);
    bar->addStretch(1);
    mkBtn(Glyph::Remove, tr("Remove selected (Del)"), [this] { removeSelected(); });
    mkBtn(Glyph::Trash, tr("Clear playlist"), [this] { clearAll(); });
    lay->addLayout(bar);

    // Reflect repeat/shuffle state (checked = yellow, like PotPlayer toggles).
    m_repeatBtn->setCheckable(true);
    connect(m_player, &PlayerController::repeatModeChanged, this,
            [this](PlayerController::RepeatMode m) {
                const QSignalBlocker b(m_repeatBtn);
                m_repeatBtn->setChecked(m != PlayerController::RepeatMode::Off);
                m_repeatBtn->setGlyph(m == PlayerController::RepeatMode::One ? Glyph::RepeatOne
                                                                            : Glyph::Repeat);
                m_repeatBtn->setToolTip(m == PlayerController::RepeatMode::Off ? tr("Repeat: off")
                    : m == PlayerController::RepeatMode::Playlist ? tr("Repeat: playlist")
                                                                  : tr("Repeat: current item"));
            });
    connect(m_player, &PlayerController::shuffleChanged, this, [this](bool on) {
        const QSignalBlocker b(m_shuffleBtn);
        m_shuffleBtn->setChecked(on);
    });

    setWidget(root);

    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_list, &QWidget::customContextMenuRequested, this, &PlaylistPanel::showListMenu);
    m_list->installEventFilter(this);   // Delete key removes selection
    connect(m_list, &QListWidget::itemActivated, this, &PlaylistPanel::onItemActivated);
    connect(m_list, &QListWidget::itemDoubleClicked, this, &PlaylistPanel::onItemActivated);
    connect(m_mpv, &MpvWidget::propertyChanged, this, &PlaylistPanel::onPropertyChanged);

    m_mpv->observeProperty(QStringLiteral("playlist"));
    m_mpv->observeProperty(QStringLiteral("playlist-pos"));
    rebuild();
}

void PlaylistPanel::onPropertyChanged(const QString& name, const QVariant& value) {
    if (name == QLatin1String("playlist")) {
        rebuild();
    } else if (name == QLatin1String("playlist-pos")) {
        m_current = value.toInt();
        // Re-highlight without a full rebuild.
        for (int i = 0; i < m_list->count(); ++i) {
            QFont f = m_list->item(i)->font();
            f.setBold(i == m_current);
            m_list->item(i)->setFont(f);
        }
        if (m_current >= 0 && m_current < m_list->count())
            m_list->setCurrentRow(m_current);
    }
}

void PlaylistPanel::rebuild() {
    const QVariantList entries = m_mpv->property(QStringLiteral("playlist")).toList();
    m_list->clear();
    int cur = -1;
    for (int i = 0; i < entries.size(); ++i) {
        const QVariantMap e = entries[i].toMap();
        QString label = e.value(QStringLiteral("title")).toString();
        if (label.isEmpty()) {
            const QString fn = e.value(QStringLiteral("filename")).toString();
            label = QFileInfo(fn).fileName();
            if (label.isEmpty())
                label = fn;
        }
        auto* item = new QListWidgetItem(QStringLiteral("%1.  %2").arg(i + 1).arg(label));
        if (e.value(QStringLiteral("current")).toBool() ||
            e.value(QStringLiteral("playing")).toBool()) {
            cur = i;
            QFont f = item->font();
            f.setBold(true);
            item->setFont(f);
        }
        m_list->addItem(item);
    }
    m_current = cur;
    if (!m_pendingSelection.isEmpty()) {             // after a move: keep the moved rows selected
        m_list->setCurrentRow(m_pendingSelection.first(), QItemSelectionModel::ClearAndSelect);
        for (int r : std::as_const(m_pendingSelection))
            if (QListWidgetItem* it = m_list->item(r))
                it->setSelected(true);
    } else if (cur >= 0) {
        m_list->setCurrentRow(cur);
    }
}

void PlaylistPanel::onItemActivated() {
    const int row = m_list->currentRow();
    if (row >= 0)
        m_player->playIndex(row);   // restarts it even when it's the current entry
}

void PlaylistPanel::addFiles() {
    const QStringList files = QFileDialog::getOpenFileNames(
        this, tr("Add File(s)"),
        QStandardPaths::writableLocation(QStandardPaths::MoviesLocation));
    if (!files.isEmpty())
        m_player->open(files, PlayerController::OpenMode::Append);
}

void PlaylistPanel::addFolder() {
    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("Add Folder"),
        QStandardPaths::writableLocation(QStandardPaths::MoviesLocation));
    if (!dir.isEmpty())
        m_player->open({dir}, PlayerController::OpenMode::Append);
}

void PlaylistPanel::addUrl() {
    bool ok = false;
    const QString url = QInputDialog::getText(this, tr("Add URL"), tr("Address:"),
                                              QLineEdit::Normal, QString(), &ok);
    if (ok && !url.trimmed().isEmpty())
        m_player->open({url.trimmed()}, PlayerController::OpenMode::Append);
}

void PlaylistPanel::removeSelected() {
    // Remove from highest index down so indices stay valid.
    QList<int> rows;
    for (auto* it : m_list->selectedItems())
        rows << m_list->row(it);
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    for (int r : rows)
        m_mpv->command({QStringLiteral("playlist-remove"), QString::number(r)});
}

void PlaylistPanel::clearAll() {
    m_mpv->command({QStringLiteral("playlist-clear")});   // keeps current item
}

QWidget* PlaylistPanel::listView() const { return m_list; }

bool PlaylistPanel::eventFilter(QObject* obj, QEvent* e) {
    if (obj == m_list && e->type() == QEvent::KeyPress
        && static_cast<QKeyEvent*>(e)->key() == Qt::Key_Delete) {
        removeSelected();
        return true;
    }
    // Enter plays the entry and stops there: Qt would pass it on to the
    // window, where Enter also toggles fullscreen.
    if (obj == m_list && e->type() == QEvent::KeyPress) {
        const auto* k = static_cast<QKeyEvent*>(e);
        if ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter)
            && (k->modifiers() & ~Qt::KeypadModifier) == Qt::NoModifier) {
            onItemActivated();
            return true;
        }
    }
    return QDockWidget::eventFilter(obj, e);
}

QList<int> PlaylistPanel::selectedRows() const {
    QList<int> rows;
    for (auto* it : m_list->selectedItems())
        rows << m_list->row(it);
    return rows;
}

QStringList PlaylistPanel::playlistFiles() const {
    QStringList files;
    for (const QVariant& v : m_mpv->property(QStringLiteral("playlist")).toList())
        files << v.toMap().value(QStringLiteral("filename")).toString();
    return files;
}

void PlaylistPanel::showListMenu(const QPoint& pos) {
    QMenu menu(this);
    const bool hasSel = !m_list->selectedItems().isEmpty();
    menu.addAction(tr("Play"), this, [this] { onItemActivated(); })->setEnabled(hasSel);
    menu.addAction(tr("Remove\tDel"), this, [this] { removeSelected(); })->setEnabled(hasSel);
    menu.addAction(tr("Move to Trash…\tShift+Del"), this, [this] { emit trashRequested(); })->setEnabled(hasSel);
    menu.addAction(tr("Open File Location"), this, [this] { openLocation(); })->setEnabled(hasSel);
    menu.addSeparator();
    QMenu* sort = menu.addMenu(tr("Sort By"));
    QAction* asc = sort->addAction(tr("Ascending (A → Z)\tCtrl+1"), this, [this] { setSortDescending(false); });
    QAction* desc = sort->addAction(tr("Descending (Z → A)\tCtrl+2"), this, [this] { setSortDescending(true); });
    asc->setCheckable(true);
    desc->setCheckable(true);
    (m_sortDesc ? desc : asc)->setChecked(true);
    sort->addSeparator();
    sort->addAction(tr("Name\tCtrl+4"), this, [this] { sortBy(int(SortKey::Name)); });
    sort->addAction(tr("Extension\tCtrl+5"), this, [this] { sortBy(int(SortKey::Extension)); });
    sort->addAction(tr("Size\tCtrl+6"), this, [this] { sortBy(int(SortKey::Size)); });
    sort->addAction(tr("Date Modified\tCtrl+8"), this, [this] { sortBy(int(SortKey::Date)); });
    sort->addAction(tr("Folder\tCtrl+0"), this, [this] { sortBy(int(SortKey::Folder)); });
    sort->addAction(tr("Randomly\tCtrl+9"), this, [this] { sortRandomly(); });
    QMenu* move = menu.addMenu(tr("Move Selected"));
    move->setEnabled(hasSel);
    move->addAction(tr("Up\tCtrl+Up"), this, [this] { moveSelected(-1); });
    move->addAction(tr("Down\tCtrl+Down"), this, [this] { moveSelected(+1); });
    move->addAction(tr("To Bottom\tCtrl+End"), this, [this] { moveSelected(kMoveToEnd); });
    menu.addAction(tr("Remove Missing Files"), this, [this] { removeMissing(); });
    menu.addSeparator();
    menu.addAction(tr("Open Playlist…"), this, [this] { openPlaylist(); });
    menu.addAction(tr("Save Playlist As…"), this, [this] { savePlaylist(); });
    menu.addSeparator();
    menu.addAction(tr("Clear"), this, [this] { clearAll(); });
    menu.exec(m_list->viewport()->mapToGlobal(pos));
}

// mpv has no sort: compute playlist-move steps that produce the sorted order.
void PlaylistPanel::sortBy(int key) {
    m_sortKey = key;
    const QStringList cur = playlistFiles();
    const QStringList target = sortedPlaylist(cur, static_cast<SortKey>(key), m_sortDesc);
    for (const auto& [from, to] : movesToReorder(cur, target))
        m_mpv->command({QStringLiteral("playlist-move"), QString::number(from), QString::number(to)});
}

void PlaylistPanel::setSortDescending(bool on) {
    m_sortDesc = on;
    sortBy(m_sortKey);
}

void PlaylistPanel::sortRandomly() {
    m_mpv->command({QStringLiteral("playlist-shuffle")});
}

void PlaylistPanel::moveSelected(int delta) {
    QList<int> rows;
    for (auto* it : m_list->selectedItems())
        rows << m_list->row(it);
    const int n = m_list->count();
    if (rows.isEmpty() || n < 2)
        return;
    QList<int> newSel;
    const QList<int> order = reorderedRows(n, rows, delta, &newSel);
    // Unique tokens per row, so duplicate files in the playlist can't confuse the moves.
    QStringList cur, target;
    for (int i = 0; i < n; ++i) {
        cur << QString::number(i);
        target << QString::number(order[i]);
    }
    const auto moves = movesToReorder(cur, target);
    if (moves.isEmpty())
        return;
    m_pendingSelection = newSel;     // every rebuild from these moves keeps it, then it lapses
    QTimer::singleShot(400, this, [this] { m_pendingSelection.clear(); });
    for (const auto& [from, to] : moves)
        m_mpv->command({QStringLiteral("playlist-move"), QString::number(from), QString::number(to)});
}

void PlaylistPanel::removeMissing() {
    const QStringList files = playlistFiles();
    for (int i = files.size() - 1; i >= 0; --i) {
        const QString& f = files.at(i);
        const bool local = !f.contains(QStringLiteral("://"));
        if (local && !QFileInfo::exists(f))
            m_mpv->command({QStringLiteral("playlist-remove"), QString::number(i)});
    }
}

void PlaylistPanel::openLocation() {
    const int row = m_list->currentRow();
    const QStringList files = playlistFiles();
    if (row < 0 || row >= files.size() || files.at(row).contains(QStringLiteral("://")))
        return;
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(files.at(row)).absolutePath()));
}

void PlaylistPanel::savePlaylist() {
    QString path = QFileDialog::getSaveFileName(this, tr("Save Playlist"),
        QStandardPaths::writableLocation(QStandardPaths::MusicLocation) + QStringLiteral("/playlist.m3u8"),
        tr("Playlist (*.m3u8 *.m3u)"));
    if (path.isEmpty())
        return;
    QList<PlaylistEntry> entries;
    for (const QVariant& v : m_mpv->property(QStringLiteral("playlist")).toList()) {
        const QVariantMap m = v.toMap();
        entries.append({m.value(QStringLiteral("filename")).toString(),
                        m.value(QStringLiteral("title")).toString()});
    }
    if (!writeM3u(path, entries))
        QMessageBox::warning(this, tr("Save Playlist"), tr("Could not write %1").arg(path));
}

void PlaylistPanel::openPlaylist() {
    const QString path = QFileDialog::getOpenFileName(this, tr("Open Playlist"),
        QStandardPaths::writableLocation(QStandardPaths::MusicLocation),
        tr("Playlists (*.m3u8 *.m3u *.pls *.cue);;All files (*)"));
    if (!path.isEmpty())
        m_mpv->command({QStringLiteral("loadlist"), path, QStringLiteral("replace")});
}

} // namespace kp
