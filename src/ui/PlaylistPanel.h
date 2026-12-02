// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDockWidget>
#include <QStringList>

class QListWidget;

namespace kp {

class MpvWidget;
class PlayerController;
class GlyphButton;

// Right-docked playlist. Mirrors mpv's "playlist" property: shows entries,
// highlights the current one, double-click to play, with add/remove/clear.
class PlaylistPanel : public QDockWidget {
    Q_OBJECT
public:
    PlaylistPanel(MpvWidget* mpv, PlayerController* player, QWidget* parent = nullptr);

    void sortBy(int key);            // kp::SortKey, in the current direction (no native sort in mpv)
    void setSortDescending(bool on); // Ctrl+1 / Ctrl+2: re-sorts by the last key
    void sortRandomly();
    void removeSelected();
    void moveSelected(int delta);    // -1 up, +1 down, kMoveToEnd
    QList<int> selectedRows() const;
    QStringList playlistFiles() const;

    QWidget* listView() const;       // the list (keeps its navigation keys while focused)

signals:
    void trashRequested();           // context menu "Move to Trash" (MainWindow does it)

protected:
    bool eventFilter(QObject* obj, QEvent* e) override;

private slots:
    void rebuild();
    void onPropertyChanged(const QString& name, const QVariant& value);
    void onItemActivated();

private:
    void addFiles();
    void addFolder();
    void addUrl();
    void clearAll();
    void showListMenu(const QPoint& pos);
    void removeMissing();
    void openLocation();
    void savePlaylist();
    void openPlaylist();

    MpvWidget* m_mpv;
    PlayerController* m_player;
    QListWidget* m_list;
    int m_sortKey = 0;               // SortKey::Name
    bool m_sortDesc = false;
    QList<int> m_pendingSelection;   // rows to select after the next rebuild
    GlyphButton* m_repeatBtn = nullptr;
    GlyphButton* m_shuffleBtn = nullptr;
    int m_current = -1;
};

} // namespace kp
