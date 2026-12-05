// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/BottomPanel.h"
#include "ui/SeekBar.h"
#include "ui/VolumeBar.h"
#include "ui/GlyphButton.h"
#include "ui/Glyphs.h"
#include "engine/MpvWidget.h"
#include "engine/PlayerController.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QMouseEvent>
#include <QVariantList>
#include <QVariantMap>
#include <cmath>

namespace kp {

BottomPanel::BottomPanel(MpvWidget* mpv, PlayerController* player, QWidget* parent)
    : QWidget(parent), m_mpv(mpv), m_player(player) {
    setFixedHeight(62);
    setMouseTracking(true);

    // ---- row 1: seek bar + volume ----
    m_seek = new SeekBar(this);
    m_mute = new GlyphButton(Glyph::Speaker, GlyphButton::Style::Glyph, this);
    m_mute->setFixedSize(22, 22);
    m_mute->setGlyphSize(13);
    m_mute->setCheckable(true);
    m_mute->setCheckedGlyph(Glyph::SpeakerMuted);
    m_mute->setToolTip(tr("Mute (M)"));
    m_volume = new VolumeBar(this);
    m_volume->setToolTip(tr("Volume (↑/↓, wheel)"));

    auto* row1 = new QHBoxLayout();
    row1->setContentsMargins(4, 0, 10, 0);
    row1->setSpacing(4);
    row1->addWidget(m_seek, 1);
    row1->addSpacing(6);
    row1->addWidget(m_mute);
    row1->addWidget(m_volume);

    // ---- row 2: transport, time, badges, toggles ----
    auto tile = [this](Glyph g, const QString& tip) {
        auto* b = new GlyphButton(g, GlyphButton::Style::Tile, this);
        b->setFixedSize(41, 40);
        b->setToolTip(tip);
        return b;
    };
    m_play = tile(Glyph::Play, tr("Play (Space)"));
    m_pause = tile(Glyph::Pause, tr("Pause (Space)"));
    m_stop = tile(Glyph::Stop, tr("Stop (F4)"));
    m_prev = tile(Glyph::Prev, tr("Back 5 s · right-click: previous file"));
    m_next = tile(Glyph::Next, tr("Forward 5 s · right-click: next file"));
    auto* open = tile(Glyph::Open, tr("Open file (F3)"));

    m_time = new QLabel(QStringLiteral("00:00:00 / 00:00:00"), this);
    m_time->setStyleSheet(QStringLiteral("QLabel { color:#c8c8c8; font-size:12px; }"));
    m_time->setCursor(Qt::PointingHandCursor);
    m_time->setToolTip(tr("Click: toggle elapsed / remaining"));
    m_time->installEventFilter(this);
    QFont tf = m_time->font();
    tf.setStyleHint(QFont::Monospace);
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
    tf.setFeature(QFont::Tag("tnum"), 1);   // tabular digits: no jitter
#endif
    m_time->setFont(tf);

    m_hwBadge = makeBadge();
    m_hwBadge->setCursor(Qt::PointingHandCursor);   // PotPlayer: click switches H/W ↔ S/W
    m_hwBadge->installEventFilter(this);
    m_vcodecBadge = makeBadge();
    m_acodecBadge = makeBadge();
    m_chanBadge = makeBadge();

    auto toggle = [this](Glyph g, const QString& tip) {
        auto* b = new GlyphButton(g, GlyphButton::Style::Glyph, this);
        b->setFixedSize(31, 40);
        b->setGlyphSize(15);
        b->setToolTip(tip);
        return b;
    };
    m_subs = toggle(Glyph::Subtitles, tr("Subtitles"));
    m_streams = toggle(Glyph::Streams, tr("Audio / video streams"));
    m_playlist = toggle(Glyph::Playlist, tr("Playlist (F6)"));
    m_playlist->setCheckable(true);
    m_panel = toggle(Glyph::ControlPanel, tr("Control panel (F7)"));
    m_panel->setCheckable(true);

    auto* row2 = new QHBoxLayout();
    row2->setContentsMargins(10, 0, 8, 0);
    row2->setSpacing(0);
    for (auto* b : {m_play, m_pause, m_stop, m_prev, m_next, open})
        row2->addWidget(b);
    row2->addSpacing(12);
    row2->addWidget(m_time);
    row2->addSpacing(10);
    for (auto* l : {m_hwBadge, m_vcodecBadge, m_acodecBadge, m_chanBadge}) {
        row2->addWidget(l);
        row2->addSpacing(5);
    }
    row2->addStretch(1);
    for (auto* b : {m_subs, m_streams, m_playlist, m_panel})
        row2->addWidget(b);

    auto* col = new QVBoxLayout(this);
    col->setContentsMargins(0, 2, 0, 0);
    col->setSpacing(0);
    col->addLayout(row1);
    col->addLayout(row2);

    // ---- wiring ----
    connect(m_play, &QAbstractButton::clicked, this, [this] {
        if (m_idle) emit openRequested();          // nothing loaded → open a file
        else m_mpv->setProperty(QStringLiteral("pause"), false);
    });
    connect(m_pause, &QAbstractButton::clicked, this,
            [this] { m_mpv->setProperty(QStringLiteral("pause"), true); });
    connect(m_stop, &QAbstractButton::clicked, m_player, &PlayerController::stop);
    connect(open, &QAbstractButton::clicked, this, &BottomPanel::openRequested);
    connect(m_prev, &QAbstractButton::clicked, this,
            [this] { m_player->seekRelative(-m_player->seekStepSmall()); });
    connect(m_next, &QAbstractButton::clicked, this,
            [this] { m_player->seekRelative(m_player->seekStepSmall()); });
    for (auto* b : {m_prev, m_next}) {
        b->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(b, &QWidget::customContextMenuRequested, this, [this, b] {
            if (b == m_prev) m_player->prev(); else m_player->next();
        });
    }
    connect(m_mute, &QAbstractButton::clicked, m_player, &PlayerController::toggleMute);
    connect(m_volume, &VolumeBar::volumeRequested, m_player, &PlayerController::setVolume);
    connect(m_playlist, &QAbstractButton::clicked, this, &BottomPanel::playlistToggleRequested);
    connect(m_panel, &QAbstractButton::clicked, this, &BottomPanel::controlPanelToggleRequested);
    connect(m_subs, &QAbstractButton::clicked, this, [this] {
        emit subtitleMenuRequested(m_subs->mapToGlobal(QPoint(0, 0)));
    });
    connect(m_streams, &QAbstractButton::clicked, this, [this] {
        emit streamMenuRequested(m_streams->mapToGlobal(QPoint(0, 0)));
    });

    connect(m_seek, &SeekBar::seekRequested, this, [this](double t, bool exact) {
        m_mpv->command({QStringLiteral("seek"), QString::number(t, 'f', 3),
                        exact ? QStringLiteral("absolute+exact")
                              : QStringLiteral("absolute+keyframes")});
        m_pos = t;
        updateTime();
    });
    connect(m_seek, &SeekBar::stepRequested, this, [this](int dir) {
        m_player->seekRelative(dir * m_player->seekStepSmall());
    });

    connect(m_mpv, &MpvWidget::propertyChanged, this, &BottomPanel::onProperty);
    for (const char* p : {"time-pos", "duration", "pause", "volume", "mute",
                          "demuxer-cache-time", "demuxer-via-network", "chapter-list", "ab-loop-a", "ab-loop-b",
                          "hwdec-current", "video-format", "audio-codec-name",
                          "audio-params/channel-count", "idle-active", "playlist-count"})
        m_mpv->observeProperty(QString::fromLatin1(p));

    updateBadges();
    updateTransport();
}

QLabel* BottomPanel::makeBadge() {
    auto* l = new QLabel(this);
    l->setStyleSheet(QStringLiteral(
        "QLabel { color:#a8a8a8; background:#262626; border:1px solid #3a3a3a;"
        " border-radius:3px; padding:0px 5px; font-size:10px; font-weight:bold; }"));
    l->setFixedHeight(16);
    l->hide();
    return l;
}

void BottomPanel::setPlaylistChecked(bool on) { const QSignalBlocker b(m_playlist); m_playlist->setChecked(on); }
void BottomPanel::setControlPanelChecked(bool on) { const QSignalBlocker b(m_panel); m_panel->setChecked(on); }

static double asTime(const QVariant& v) {
    bool ok = false;
    const double d = v.toDouble(&ok);
    return ok ? d : std::nan("");   // "no" (unset) → NaN
}

void BottomPanel::onProperty(const QString& name, const QVariant& v) {
    if (name == QLatin1String("time-pos")) {
        m_pos = v.toDouble();
        if (!m_seek->isScrubbing())
            m_seek->setPosition(m_pos);
        updateTime();
    } else if (name == QLatin1String("duration")) {
        m_dur = v.toDouble();
        m_seek->setDuration(m_dur);
        updateTime();
    } else if (name == QLatin1String("pause")) {
        m_paused = v.toBool();
        updateTransport();
    } else if (name == QLatin1String("volume")) {
        m_volume->setVolume(static_cast<int>(std::lround(v.toDouble())));
    } else if (name == QLatin1String("mute")) {
        const QSignalBlocker b(m_mute);
        m_mute->setChecked(v.toBool());
        m_volume->setMuted(v.toBool());
    } else if (name == QLatin1String("demuxer-cache-time")
               || name == QLatin1String("demuxer-via-network")) {
        // Buffered range: only for network streams (as PotPlayer). For local
        // files it's just mpv's read-ahead and says nothing useful.
        if (name == QLatin1String("demuxer-cache-time"))
            m_cacheTime = v.toDouble();
        else
            m_network = v.toBool();
        m_seek->setBuffered(m_network ? m_cacheTime : 0.0);
    } else if (name == QLatin1String("chapter-list")) {
        QList<double> starts;
        for (const QVariant& c : v.toList())
            starts << c.toMap().value(QStringLiteral("time")).toDouble();
        m_seek->setChapters(starts);
    } else if (name == QLatin1String("ab-loop-a") || name == QLatin1String("ab-loop-b")) {
        m_seek->setAbLoop(asTime(m_mpv->property(QStringLiteral("ab-loop-a"))),
                          asTime(m_mpv->property(QStringLiteral("ab-loop-b"))));
    } else if (name == QLatin1String("hwdec-current")) {
        const QString hw = v.toString();
        m_hw = hw.isEmpty() ? QString() : (hw == QLatin1String("no") ? QStringLiteral("S/W")
                                                                     : QStringLiteral("H/W"));
        if (!hw.isEmpty() && hw != QLatin1String("no"))
            m_hwBadge->setToolTip(tr("Hardware decoding: %1 · click for software").arg(hw));
        else
            m_hwBadge->setToolTip(tr("Software decoding · click for hardware"));
        updateBadges();
    } else if (name == QLatin1String("video-format")) {
        m_vcodec = v.toString().toUpper();
        updateBadges();
    } else if (name == QLatin1String("audio-codec-name")) {
        m_acodec = v.toString().toUpper();
        updateBadges();
    } else if (name == QLatin1String("audio-params/channel-count")) {
        const int n = v.toInt();
        m_chans = n <= 0 ? QString()
                : n == 1 ? QStringLiteral("MONO") : n == 2 ? QStringLiteral("2.0")
                : n == 6 ? QStringLiteral("5.1") : n == 8 ? QStringLiteral("7.1")
                : QStringLiteral("%1CH").arg(n);
        updateBadges();
    } else if (name == QLatin1String("playlist-count")) {
        m_count = v.toInt();
        updateTransport();
    } else if (name == QLatin1String("idle-active")) {
        m_idle = v.toBool();
        updateTransport();
        if (m_idle) {
            m_pos = m_dur = 0;
            m_seek->setDuration(0);
            m_hw.clear(); m_vcodec.clear(); m_acodec.clear(); m_chans.clear();
            updateBadges();
            updateTime();
        }
    }
}

// Play is live when paused or idle (idle → opens a file); Pause only while playing.
void BottomPanel::updateTransport() {
    m_play->setEnabled(m_idle || m_paused);
    m_pause->setEnabled(!m_idle && !m_paused);
    m_stop->setEnabled(!m_idle);
    // After Stop the playlist stays, so stepping through it still works.
    m_prev->setEnabled(!m_idle || m_count > 0);
    m_next->setEnabled(!m_idle || m_count > 0);
}

void BottomPanel::updateTime() {
    const QString cur = m_showRemaining && m_dur > 0
        ? QStringLiteral("-") + formatClock(m_dur - m_pos) : formatClock(m_pos);
    m_time->setText(QStringLiteral("%1 / %2").arg(cur, formatClock(m_dur)));
}

void BottomPanel::updateBadges() {
    // PotPlayer hides the info badges when the bar gets narrow.
    const bool room = width() >= 640;
    const auto set = [room](QLabel* l, const QString& t) {
        l->setText(t);
        l->setVisible(room && !t.isEmpty());
    };
    set(m_hwBadge, m_hw);
    set(m_vcodecBadge, m_vcodec);
    set(m_acodecBadge, m_acodec);
    set(m_chanBadge, m_chans);
    m_hwBadge->setStyleSheet(m_hw == QLatin1String("H/W")
        ? QStringLiteral("QLabel { color:#1e1e1e; background:#fae100; border:1px solid #fae100;"
                         " border-radius:3px; padding:0px 5px; font-size:10px; font-weight:bold; }")
        : QStringLiteral("QLabel { color:#a8a8a8; background:#262626; border:1px solid #3a3a3a;"
                         " border-radius:3px; padding:0px 5px; font-size:10px; font-weight:bold; }"));
}

void BottomPanel::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    updateBadges();
}

bool BottomPanel::eventFilter(QObject* obj, QEvent* e) {
    if (obj == m_time && e->type() == QEvent::MouseButtonPress) {
        m_showRemaining = !m_showRemaining;
        updateTime();
        return true;
    }
    if (obj == m_hwBadge && e->type() == QEvent::MouseButtonPress
        && static_cast<QMouseEvent*>(e)->button() == Qt::LeftButton) {
        emit hwdecToggleRequested();
        return true;
    }
    return QWidget::eventFilter(obj, e);
}

void BottomPanel::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), palette::chrome);
    p.fillRect(QRect(0, 0, width(), 1), palette::chromeEdge);
}

} // namespace kp
