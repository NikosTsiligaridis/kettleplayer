// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QWidget>

class QLabel;

namespace kp {

class MpvWidget;
class PlayerController;
class SeekBar;
class VolumeBar;
class GlyphButton;

// PotPlayer's video-skin bottom bar (62 px), two rows:
//   [=========== seek bar ===========================] [🔊][volume]
//   [▶][‖][■][⏮][⏭][⏏] 00:00:12 / 00:00:43 [H/W][HEVC][AAC][2.0] … [CC][⧉][≡][⚙]
// ⏮/⏭: click = step back/forward, right-click = previous/next file (as PotPlayer).
class BottomPanel : public QWidget {
    Q_OBJECT
public:
    BottomPanel(MpvWidget* mpv, PlayerController* player, QWidget* parent = nullptr);

    void setPlaylistChecked(bool on);
    void setControlPanelChecked(bool on);
    SeekBar* seekBar() const { return m_seek; }

signals:
    void openRequested();
    void hwdecToggleRequested();   // H/W·S/W badge clicked
    void playlistToggleRequested();
    void controlPanelToggleRequested();
    void subtitleMenuRequested(const QPoint& globalPos);
    void streamMenuRequested(const QPoint& globalPos);

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    bool eventFilter(QObject* obj, QEvent* e) override;

private slots:
    void onProperty(const QString& name, const QVariant& value);

private:
    void updateTime();
    void updateBadges();
    void updateTransport();
    QLabel* makeBadge();

    MpvWidget* m_mpv;
    PlayerController* m_player;
    SeekBar* m_seek;
    VolumeBar* m_volume;
    GlyphButton* m_mute;
    GlyphButton* m_play;
    GlyphButton* m_pause;
    GlyphButton* m_stop;
    GlyphButton* m_prev;
    GlyphButton* m_next;
    GlyphButton* m_playlist;
    GlyphButton* m_panel;
    GlyphButton* m_subs;
    GlyphButton* m_streams;
    QLabel* m_time;
    QLabel* m_hwBadge;
    QLabel* m_vcodecBadge;
    QLabel* m_acodecBadge;
    QLabel* m_chanBadge;

    double m_pos = 0.0, m_dur = 0.0;
    bool m_showRemaining = false;
    bool m_idle = true;
    int m_count = 0;             // playlist-count
    bool m_paused = false;
    bool m_network = false;      // demuxer-via-network: show the buffered range
    double m_cacheTime = 0.0;
    QString m_hw, m_vcodec, m_acodec, m_chans;
};

} // namespace kp
