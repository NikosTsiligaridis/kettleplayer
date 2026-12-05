// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/MainWindow.h"
#include "ui/Osd.h"
#include "ui/IdleScreen.h"
#include "ui/ThumbnailPopup.h"
#include "ui/SeekBar.h"
#include "engine/Thumbnailer.h"
#include "subs/WhisperService.h"
#include "subs/WhisperModels.h"
#include "ui/TitleBar.h"
#include "ui/BottomPanel.h"
#include "ui/PlaylistPanel.h"
#include "ui/ControlPanel.h"
#include "ui/PreferencesDialog.h"
#include "ui/SubtitleDownloadDialog.h"
#include "ui/Glyphs.h"
#include "engine/MpvWidget.h"
#include "engine/PlayerController.h"
#include "app/CommandDispatcher.h"
#include "app/FolderScan.h"
#include "app/PlaylistOps.h"
#include "app/CommandLine.h"
#include "platform/ScreenSaverInhibitor.h"
#include "platform/Trash.h"

#include <QApplication>
#include <QTimer>
#include <QFile>
#include <QCursor>
#include <QEvent>
#include <QDebug>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QContextMenuEvent>
#include <QResizeEvent>
#include <QCloseEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QFileDialog>
#include <QInputDialog>
#include <QLineEdit>
#include <QAbstractSpinBox>
#include <QComboBox>
#include <QKeySequenceEdit>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QMenu>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QFileInfo>
#include <QWindow>
#include <QUrl>
#include <QSystemTrayIcon>
#include <QMessageBox>
#include <QProgressDialog>
#include <QClipboard>
#include <QPushButton>
#include <QDir>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusConnection>

namespace kp {

namespace {
constexpr int kResizeMargin = 6;   // px band at the frameless window edges
}

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowFlag(Qt::FramelessWindowHint, true);   // our own PotPlayer title bar
    setWindowTitle(QStringLiteral("KettlePlayer"));
    setAcceptDrops(true);
    setMinimumSize(480, 300);
    resize(960, 600);

    m_mpv = new MpvWidget(this);
    m_player = new PlayerController(m_mpv, this);
    m_dispatch = new CommandDispatcher(this);
    m_inhibitor = new ScreenSaverInhibitor(m_mpv, this);
    m_whisper = new WhisperService(this);
    connect(m_whisper, &WhisperService::subtitlesUpdated, this,
            [this](const QString& path, const QString& lang) {
                if (m_player->currentPath() == m_whisper->mediaPath())
                    m_player->addOrReloadSubtitle(path, QStringLiteral("Whisper"), lang);
            });
    connect(m_whisper, &WhisperService::status, this,
            [this](const QString& msg) { m_osd->showMessage(msg, 2500); });
    connect(m_whisper, &WhisperService::failed, this, [this](const QString& err) {
        QMessageBox::warning(this, tr("Whisper"), err);
    });
    connect(m_player, &PlayerController::positionChanged, this, [this](double t, double) {
        if (m_whisper->isRunning())
            m_whisper->setPlaybackPosition(t);
    });

    // ---- chrome ----
    m_titleBar = new TitleBar(this);
    setMenuWidget(m_titleBar);   // spans the full width, above docks

    m_bottom = new BottomPanel(m_mpv, m_player);
    m_body = new QWidget(this);
    m_bodyLayout = new QVBoxLayout(m_body);
    m_bodyLayout->setContentsMargins(0, 0, 0, 0);
    m_bodyLayout->setSpacing(0);
    m_bodyLayout->addWidget(m_mpv, 1);
    m_bodyLayout->addWidget(m_bottom);
    setCentralWidget(m_body);

    m_idleScreen = new IdleScreen(m_mpv);   // below the OSD
    m_osd = new Osd(m_mpv);

    // Seek-bar thumbnail previews.
    m_thumbs = new Thumbnailer(this);
    m_thumbPopup = new ThumbnailPopup(m_mpv);
    SeekBar* seek = m_bottom->seekBar();
    connect(seek, &SeekBar::hoverAt, this, [this, seek](double t, int localX) {
        if (!m_thumbsActive)
            return;
        m_thumbPopup->setTime(t);
        m_thumbs->request(t);
        const QPoint g = seek->mapToGlobal(QPoint(localX, 0));
        const QPoint inVideo = m_mpv->mapFromGlobal(g);
        m_thumbPopup->placeAt(inVideo.x(), std::min(m_mpv->height(), inVideo.y()) - 8);
        m_thumbPopup->show();
    });
    connect(seek, &SeekBar::hoverLeft, m_thumbPopup, &QWidget::hide);
#ifdef KP_DEV_HOOKS
    // Test hook: KP_HOVER_SEEK=<seconds> simulates hovering the seek bar there
    // shortly after the first file loads (verifies previews without a mouse).
    if (qEnvironmentVariableIsSet("KP_HOVER_SEEK")) {
        const double t = qEnvironmentVariable("KP_HOVER_SEEK").toDouble();
        auto* once = new QMetaObject::Connection;
        *once = connect(m_mpv, &MpvWidget::fileLoaded, this, [this, seek, t, once] {
            QObject::disconnect(*once);
            delete once;
            QTimer::singleShot(800, this, [seek, t] {
                const double d = seek->duration();
                const int x = d > 0 ? static_cast<int>(8 + (seek->width() - 16) * t / d) : seek->width() / 2;
                emit seek->hoverAt(t, x);
            });
        });
    }
#endif
    connect(m_thumbs, &Thumbnailer::ready, this, [this, seek](double, const QImage& img) {
        if (!m_thumbPopup->isVisible())
            return;
        const QPoint keepCenter(m_thumbPopup->x() + m_thumbPopup->width() / 2,
                                m_thumbPopup->y() + m_thumbPopup->height());
        m_thumbPopup->setImage(img);
        m_thumbPopup->placeAt(keepCenter.x(), keepCenter.y());
        Q_UNUSED(seek);
    });

    m_playlist = new PlaylistPanel(m_mpv, m_player, this);
    connect(m_playlist, &PlaylistPanel::trashRequested, this, &MainWindow::trashFiles);
    addDockWidget(Qt::RightDockWidgetArea, m_playlist);
    m_playlist->hide();
    m_controlPanel = new ControlPanel(m_mpv, m_player, this);
    addDockWidget(Qt::RightDockWidgetArea, m_controlPanel);
    m_controlPanel->hide();
    connect(m_playlist, &QDockWidget::visibilityChanged, m_bottom,
            [this](bool v) { m_bottom->setPlaylistChecked(v); });
    connect(m_controlPanel, &QDockWidget::visibilityChanged, m_bottom,
            [this](bool v) { m_bottom->setControlPanelChecked(v); });

    // ---- title bar actions ----
    connect(m_titleBar, &TitleBar::menuRequested, this, &MainWindow::showContextMenu);
    connect(m_titleBar, &TitleBar::minimizeRequested, this, &QWidget::showMinimized);
    connect(m_titleBar, &TitleBar::maximizeToggleRequested, this, &MainWindow::toggleMaximize);
    connect(m_titleBar, &TitleBar::fullscreenRequested, this, [this] { toggleFullscreen(false); });
    connect(m_titleBar, &TitleBar::closeRequested, this, &QWidget::close);
    connect(m_titleBar, &TitleBar::pinToggled, this, [this](bool on) {
        setWindowFlag(Qt::WindowStaysOnTopHint, on);
        show();   // re-applying window flags requires showing again
        m_osd->showMessage(on ? tr("Stay on top: on") : tr("Stay on top: off"));
    });

    // ---- bottom panel actions ----
    connect(m_bottom, &BottomPanel::openRequested, this, &MainWindow::openFilesDialog);
    connect(m_bottom, &BottomPanel::hwdecToggleRequested, this,
            [this] { m_player->toggleHwdec(m_config.hwdecMode()); });
    connect(m_bottom, &BottomPanel::playlistToggleRequested, this, &MainWindow::togglePlaylist);
    connect(m_bottom, &BottomPanel::controlPanelToggleRequested, this,
            &MainWindow::toggleControlPanel);
    connect(m_bottom, &BottomPanel::subtitleMenuRequested, this, &MainWindow::showSubtitleMenu);
    connect(m_bottom, &BottomPanel::streamMenuRequested, this, &MainWindow::showStreamMenu);

    // ---- cursor / fullscreen-controls auto-hide ----
    m_hideTimer = new QTimer(this);
    m_hideTimer->setSingleShot(true);
    connect(m_hideTimer, &QTimer::timeout, this, [this] {
        if (m_paused || m_bottom->underMouse())
            return;
        m_mpv->setCursor(Qt::BlankCursor);
        if (m_fullscreen)
            m_bottom->hide();
    });
    m_mpv->setMouseTracking(true);
    m_mpv->installEventFilter(this);
    m_bottom->installEventFilter(this);
    qApp->installEventFilter(this);   // frameless edge resizing

    connect(m_player, &PlayerController::osd, m_osd, &Osd::showMessage);
    connect(m_player, &PlayerController::playStateChanged, this, [this](bool paused) {
        m_paused = paused;
        if (paused)
            revealControls();
    });
    connect(m_player, &PlayerController::positionCheckpoint, this,
            [this](const QString& path, double pos, double dur) {
                if (path != m_introPath)
                    m_config.saveResumePosition(path, pos, dur);
            });
    connect(m_mpv, &MpvWidget::mpvMessage, this, [](const QString& text) {
        if (!text.isEmpty())
            qWarning().noquote() << "[mpv]" << text;
    });
    connect(m_mpv, &MpvWidget::fileLoaded, this, [this] {
        // mpv may deliver "file loaded" before idle-active turns false: a
        // loaded file means mpv isn't idle, so the title and logo use that.
        m_mpvIdle = false;
        if (m_whisper->isRunning() && m_whisper->mediaPath() != m_player->currentPath()) {
            m_whisper->stop();                         // it was for the previous file
            m_osd->showMessage(tr("Whisper stopped"), 1500);
        }
        if (m_player->currentPath() != m_introPath)
            m_config.addRecent(m_player->currentPath());
        refreshThumbnailSource();
        updateTitle();
        revealControls();
        const double at = m_config.resumePosition(m_player->currentPath());
        if (at > 0) {
            m_mpv->command({QStringLiteral("seek"), QString::number(at),
                            QStringLiteral("absolute")});
            const int m = static_cast<int>(at) / 60, s = static_cast<int>(at) % 60;
            m_osd->showMessage(tr("Resumed at %1:%2")
                                   .arg(m).arg(s, 2, 10, QLatin1Char('0')), 2500);
        }
    });
    connect(m_mpv, &MpvWidget::endFile, this, [this] { m_switchingFile = true; });
    connect(m_mpv, &MpvWidget::fileLoaded, this, [this] {
        m_switchingFile = false;
        m_audioOnly = currentHasNoVideo();
        updateIdleScreen();
    });
    m_mpv->observeProperty(QStringLiteral("vid"));
    connect(m_mpv, &MpvWidget::propertyChanged, this, [this](const QString& n, const QVariant& v) {
        if (n == QLatin1String("vid") && !m_switchingFile && !m_mpvIdle) {
            m_audioOnly = currentHasNoVideo();   // video track switched on/off
            updateIdleScreen();
        }
        if (n == QLatin1String("idle-active")) {
            const bool wasIdle = m_mpvIdle;
            m_mpvIdle = v.toBool();
            if (m_mpvIdle) {
                m_audioOnly = false;
                updateIdleScreen();
                refreshThumbnailSource();
                m_titleOverride.clear();
                updateTitle();
            } else if (wasIdle) {
                m_switchingFile = true;   // keep the logo until the file has loaded
            }
        }
    });

    // Restore remembered volume and window geometry.
    m_player->setVolume(m_config.volume());
    if (m_config.muted())
        m_player->toggleMute();
    const QByteArray geo = m_config.windowGeometry();
    if (!geo.isEmpty())
        restoreGeometry(geo);

    // When the playlist ends (PotPlayer "When Playback Finished").
    for (const char* p : {"eof-reached", "playlist-count", "playlist-pos", "loop-file", "loop-playlist"})
        m_mpv->observeProperty(QString::fromLatin1(p));
    connect(m_mpv, &MpvWidget::propertyChanged, this, [this](const QString& n, const QVariant& v) {
        if (n == QLatin1String("eof-reached") && v.toBool())
            checkPlaylistEnd();
    });
    connect(m_mpv, &MpvWidget::fileLoaded, this, [this] { m_endHandled = false; });
    m_powerTimer = new QTimer(this);
    m_powerTimer->setInterval(1000);
    connect(m_powerTimer, &QTimer::timeout, this, [this] {
        if (--m_powerLeft <= 0) {
            m_powerTimer->stop();
            firePowerAction();
            return;
        }
        m_osd->showMessage(tr("%1 in %2 s — press any key or click to cancel")
                               .arg(endActionLabel(m_endAction)).arg(m_powerLeft), 1500);
    });

    // Repeat / shuffle: restore and persist.
    m_player->setRepeatMode(static_cast<PlayerController::RepeatMode>(m_config.repeatMode()), false);
    m_player->setShuffle(m_config.shuffle(), false);
    connect(m_player, &PlayerController::repeatModeChanged, this,
            [this](PlayerController::RepeatMode m) { m_config.setRepeatMode(static_cast<int>(m)); });
    connect(m_player, &PlayerController::shuffleChanged, this,
            [this](bool on) { m_config.setShuffle(on); });

    m_clickTimer = new QTimer(this);
    m_clickTimer->setSingleShot(true);
    connect(m_clickTimer, &QTimer::timeout, this, [this] { runMouseAction(m_pendingClick); });

    registerCommands();
    applySettings();
    reloadHotkeys();
    updateTitle();
}

MainWindow::~MainWindow() {
    qApp->removeEventFilter(this);
}

void MainWindow::runMouseAction(MouseSlot slot) {
    const QString token = m_mouseActions.value(int(slot));
    if (token.isEmpty())
        return;
    if (token == QLatin1String("seek-forward") || token == QLatin1String("seek-backward")) {
        // The mouse has its own step (Preferences → Playback), not the arrow keys' one.
        m_player->seekRelative(token == QLatin1String("seek-forward") ? m_mouseSeek : -m_mouseSeek);
        return;
    }
    const Command cmd = commandTokens().value(token, Command::None);
    if (cmd != Command::None)
        m_dispatch->dispatch(cmd);
}

void MainWindow::mouseClick(MouseSlot single, MouseSlot dbl) {
    if (m_mouseActions.value(int(dbl)).isEmpty()) {
        runMouseAction(single);                      // nothing on double-click: no need to wait
        return;
    }
    m_pendingClick = single;
    m_clickTimer->start(QApplication::doubleClickInterval());
}

void MainWindow::reloadHotkeys() {
    m_hotkeys.loadDefaults();
    m_hotkeys.applyOverrides(m_config.userBindings());
}

// ---- command wiring ---------------------------------------------------------
void MainWindow::registerCommands() {
    auto* d = m_dispatch;
    auto* p = m_player;

    d->registerHandler(Command::OpenFiles, [this] { openFilesDialog(); });
    d->registerHandler(Command::OpenFolder, [this] { openFolderDialog(); });
    d->registerHandler(Command::OpenUrl, [this] { openUrlDialog(); });
    d->registerHandler(Command::ReopenLast, [this] { reopenLast(); });

    d->registerHandler(Command::PlayPause, [p] { p->playPause(); });
    d->registerHandler(Command::Stop, [p] { p->stop(); });
    d->registerHandler(Command::Next, [p] { p->next(); });
    d->registerHandler(Command::Prev, [p] { p->prev(); });

    d->registerHandler(Command::SeekForward, [p] { p->seekRelative(p->seekStepSmall()); });
    d->registerHandler(Command::SeekBackward, [p] { p->seekRelative(-p->seekStepSmall()); });
    d->registerHandler(Command::SeekForwardMed, [p] { p->seekRelative(p->seekStepMedium()); });
    d->registerHandler(Command::SeekBackwardMed, [p] { p->seekRelative(-p->seekStepMedium()); });
    d->registerHandler(Command::SeekForwardLarge, [p] { p->seekRelative(p->seekStepLarge()); });
    d->registerHandler(Command::SeekBackwardLarge, [p] { p->seekRelative(-p->seekStepLarge()); });
    d->registerHandler(Command::FrameStep, [p] { p->frameStep(true); });
    d->registerHandler(Command::FrameBackStep, [p] { p->frameStep(false); });

    d->registerHandler(Command::SpeedUp, [p] { p->nudgeSpeed(1.1); });
    d->registerHandler(Command::SpeedDown, [p] { p->nudgeSpeed(1.0 / 1.1); });
    d->registerHandler(Command::SpeedReset, [p] { p->resetSpeed(); });

    d->registerHandler(Command::VolumeUp, [p] { p->changeVolume(5); });
    d->registerHandler(Command::VolumeDown, [p] { p->changeVolume(-5); });
    d->registerHandler(Command::Mute, [p] { p->toggleMute(); });

    d->registerHandler(Command::CycleVideo, [p] { p->cycleVideo(); });
    d->registerHandler(Command::CycleAudio, [p] { p->cycleAudio(); });
    d->registerHandler(Command::CycleSubtitle, [p] { p->cycleSubtitle(); });
    d->registerHandler(Command::ToggleSubtitles, [p] { p->toggleSubtitles(); });
    d->registerHandler(Command::LoadSubtitle, [this] { loadSubtitleDialog(); });
    d->registerHandler(Command::DownloadSubtitles, [this] { downloadSubtitlesDialog(); });
    d->registerHandler(Command::WhisperSubtitles, [this] { toggleWhisper(); });

    d->registerHandler(Command::SubSyncInc, [p] { p->adjustSubDelay(+0.1); });
    d->registerHandler(Command::SubSyncDec, [p] { p->adjustSubDelay(-0.1); });
    d->registerHandler(Command::SubSyncReset, [p] { p->resetSubDelay(); });
    d->registerHandler(Command::SubSizeInc, [p] { p->subScaleStep(true); });
    d->registerHandler(Command::SubSizeDec, [p] { p->subScaleStep(false); });
    d->registerHandler(Command::SubBold, [p] { p->toggleSubBold(); });
    d->registerHandler(Command::SubPosUp, [p] { p->subPosStep(-1); });
    d->registerHandler(Command::SubPosDown, [p] { p->subPosStep(+1); });
    d->registerHandler(Command::SubPosReset, [p] { p->resetSubPos(); });

    d->registerHandler(Command::AudSyncInc, [p] { p->adjustAudioDelay(+0.1); });
    d->registerHandler(Command::AudSyncDec, [p] { p->adjustAudioDelay(-0.1); });
    d->registerHandler(Command::AudSyncReset, [p] { p->resetAudioDelay(); });

    d->registerHandler(Command::AbSetA, [p] { p->abSetA(); });
    d->registerHandler(Command::AbSetB, [p] { p->abSetB(); });
    d->registerHandler(Command::AbClear, [p] { p->abClear(); });
    d->registerHandler(Command::PrevChapter, [p] { p->prevChapter(); });
    d->registerHandler(Command::NextChapter, [p] { p->nextChapter(); });
    d->registerHandler(Command::TogglePlaylist, [this] { togglePlaylist(); });
    d->registerHandler(Command::CycleRepeat, [p] { p->cycleRepeat(); });
    d->registerHandler(Command::SortPlaylistName, [this] { m_playlist->sortBy(int(SortKey::Name)); });
    d->registerHandler(Command::SortPlaylistNameDesc, [this] {
        m_playlist->setSortDescending(true);
        m_playlist->sortBy(int(SortKey::Name));
    });
    d->registerHandler(Command::SortPlaylistAsc, [this] { m_playlist->setSortDescending(false); });
    d->registerHandler(Command::SortPlaylistDesc, [this] { m_playlist->setSortDescending(true); });
    d->registerHandler(Command::SortPlaylistExt, [this] { m_playlist->sortBy(int(SortKey::Extension)); });
    d->registerHandler(Command::SortPlaylistSize, [this] { m_playlist->sortBy(int(SortKey::Size)); });
    d->registerHandler(Command::SortPlaylistDate, [this] { m_playlist->sortBy(int(SortKey::Date)); });
    d->registerHandler(Command::SortPlaylistRandom, [this] { m_playlist->sortRandomly(); });
    d->registerHandler(Command::SortPlaylistFolder, [this] { m_playlist->sortBy(int(SortKey::Folder)); });
    // Editing acts on the playlist's selection, so only while it is shown.
    d->registerHandler(Command::PlaylistMoveUp, [this] { if (m_playlist->isVisible()) m_playlist->moveSelected(-1); });
    d->registerHandler(Command::PlaylistMoveDown, [this] { if (m_playlist->isVisible()) m_playlist->moveSelected(+1); });
    d->registerHandler(Command::PlaylistMoveToEnd, [this] { if (m_playlist->isVisible()) m_playlist->moveSelected(kMoveToEnd); });
    d->registerHandler(Command::PlaylistRemove, [this] { if (m_playlist->isVisible()) m_playlist->removeSelected(); });
    // Keyframe steps: a keyframe seek snaps backward/forward from just past the position.
    d->registerHandler(Command::PrevKeyframe, [this] {
        m_mpv->command({QStringLiteral("seek"), QStringLiteral("-0.1"), QStringLiteral("relative+keyframes")});
    });
    d->registerHandler(Command::NextKeyframe, [this] {
        m_mpv->command({QStringLiteral("seek"), QStringLiteral("0.1"), QStringLiteral("relative+keyframes")});
    });
    d->registerHandler(Command::JumpToTime, [this] { jumpToTimeDialog(); });
    d->registerHandler(Command::ShowShortInfo, [this] { showShortInfo(); });
    d->registerHandler(Command::ToggleStayOnTop, [this] { m_titleBar->togglePin(); });
    d->registerHandler(Command::TrashFiles, [this] { trashFiles(); });
    d->registerHandler(Command::ShowContextMenu, [this] { showContextMenu(QCursor::pos()); });
    d->registerHandler(Command::ToggleShuffle, [p] { p->setShuffle(!p->shuffle()); });
    d->registerHandler(Command::ToggleControlPanel, [this] { toggleControlPanel(); });

    d->registerHandler(Command::ZoomIn, [p] { p->zoomStep(+0.1); });
    d->registerHandler(Command::ZoomOut, [p] { p->zoomStep(-0.1); });
    d->registerHandler(Command::FrameReset, [p] { p->resetFrame(); });
    d->registerHandler(Command::StretchH, [p] { p->stretchStep(true, +0.05); });
    d->registerHandler(Command::CompressH, [p] { p->stretchStep(true, -0.05); });
    d->registerHandler(Command::StretchV, [p] { p->stretchStep(false, +0.05); });
    d->registerHandler(Command::CompressV, [p] { p->stretchStep(false, -0.05); });
    d->registerHandler(Command::PanLeft, [p] { p->panStep(-0.02, 0); });
    d->registerHandler(Command::PanRight, [p] { p->panStep(+0.02, 0); });
    d->registerHandler(Command::PanUp, [p] { p->panStep(0, -0.02); });
    d->registerHandler(Command::PanDown, [p] { p->panStep(0, +0.02); });
    d->registerHandler(Command::CycleRotation, [p] { p->cycleRotation(); });
    d->registerHandler(Command::FlipHorizontal, [p] { p->toggleFlip(true); });
    d->registerHandler(Command::FlipVertical, [p] { p->toggleFlip(false); });
    d->registerHandler(Command::CycleDeinterlace, [p] { p->cycleDeinterlace(); });
    d->registerHandler(Command::ToggleHwdec, [this] { m_player->toggleHwdec(m_config.hwdecMode()); });

    d->registerHandler(Command::BrightnessDown, [p] { p->adjustColor(QStringLiteral("brightness"), -1); });
    d->registerHandler(Command::BrightnessUp, [p] { p->adjustColor(QStringLiteral("brightness"), +1); });
    d->registerHandler(Command::ContrastDown, [p] { p->adjustColor(QStringLiteral("contrast"), -1); });
    d->registerHandler(Command::ContrastUp, [p] { p->adjustColor(QStringLiteral("contrast"), +1); });
    d->registerHandler(Command::SaturationDown, [p] { p->adjustColor(QStringLiteral("saturation"), -1); });
    d->registerHandler(Command::SaturationUp, [p] { p->adjustColor(QStringLiteral("saturation"), +1); });
    d->registerHandler(Command::HueDown, [p] { p->adjustColor(QStringLiteral("hue"), -1); });
    d->registerHandler(Command::HueUp, [p] { p->adjustColor(QStringLiteral("hue"), +1); });
    d->registerHandler(Command::ColorReset, [p] { p->resetColor(); });
    d->registerHandler(Command::ScreenshotSource, [p] { p->screenshot(false); });
    d->registerHandler(Command::ScreenshotWindow, [p] { p->screenshot(true); });

    d->registerHandler(Command::ToggleFullscreen, [this] { toggleFullscreen(false); });
    d->registerHandler(Command::ToggleFullscreenStretch, [this] { toggleFullscreen(true); });
    d->registerHandler(Command::ExitFullscreen, [this] { exitFullscreen(); });
    d->registerHandler(Command::CycleAspect, [p] { p->cycleAspect(); });
    d->registerHandler(Command::WindowHalf, [this] { setWindowScale(0.5); });
    d->registerHandler(Command::WindowNormal, [this] { setWindowScale(1.0); });
    d->registerHandler(Command::WindowOneAndHalf, [this] { setWindowScale(1.5); });
    d->registerHandler(Command::WindowDouble, [this] { setWindowScale(2.0); });
    d->registerHandler(Command::WindowMax, [this] { setWindowMaximized(); });

    d->registerHandler(Command::ShowPlaybackInfo, [this] { showPlaybackInfo(); });
    d->registerHandler(Command::CycleEndAction, [this] { setEndAction(nextEndAction(m_endAction)); });
    d->registerHandler(Command::Preferences, [this] { openPreferences(); });
    d->registerHandler(Command::Quit, [this] { close(); });
}

// ---- CLI --------------------------------------------------------------------
void MainWindow::applyCli(const CliOptions& opts) {
    if (!opts.preset.isEmpty())
        applyPreset(opts.preset);
    if (opts.volume)
        m_player->setVolume(*opts.volume);

    // First run: the intro plays first, before anything the user opened, and
    // stays in the playlist until something replaces it.
    QString intro;
    if (!m_config.introPlayed()) {
        intro = prepareIntro();
        if (!intro.isEmpty())
            m_config.setIntroPlayed(true);
    }

    if (!opts.content.isEmpty()) {
        const auto mode = opts.append ? PlayerController::OpenMode::Append
                        : (opts.insertNext ? PlayerController::OpenMode::InsertNext
                                           : PlayerController::OpenMode::Replace);
        if (mode == PlayerController::OpenMode::Replace) {
            openUserContent(opts.content, intro);
        } else {
            if (!intro.isEmpty())
                m_player->open({intro});
            m_player->open(playableItems(opts.content), mode);
        }
        m_lastContent = opts.content;
    } else if (!intro.isEmpty()) {
        m_player->open({intro});
    }
    for (const QString& sub : opts.subtitles)
        m_player->loadSubtitle(sub);
    for (const QString& aud : opts.externalAudio)
        m_player->loadExternalAudio(aud);

    if (!opts.title.isEmpty()) {
        m_titleOverride = opts.title;
        updateTitle();
    }

    if (opts.seekSeconds) {   // one-shot seek once the file is loaded
        const double at = *opts.seekSeconds;
        auto* conn = new QMetaObject::Connection;
        *conn = connect(m_mpv, &MpvWidget::fileLoaded, this, [this, at, conn] {
            m_mpv->command({QStringLiteral("seek"), QString::number(at),
                            QStringLiteral("absolute")});
            QObject::disconnect(*conn);
            delete conn;
        });
    }
}

void MainWindow::handleRemoteOpen(const QStringList& args) {
    applyCli(parseCommandLine(args));
    if (isMinimized())
        showNormal();
    raise();
    activateWindow();
}

bool MainWindow::runCommandToken(const QString& token) {
    const Command cmd = commandFromToken(token.trimmed());
    return cmd != Command::None && m_dispatch->dispatch(cmd);
}

// ---- when the playlist ends ---------------------------------------------------
void MainWindow::setEndAction(EndAction a, bool announce) {
    m_endAction = a;
    if (announce)
        m_osd->showMessage(tr("When playlist ends: %1").arg(endActionLabel(a)), 2000);
}

void MainWindow::checkPlaylistEnd() {
    if (m_endHandled)
        return;
    const bool done = playlistFinished(
        m_mpv->propertyBool(QStringLiteral("eof-reached")),
        static_cast<int>(m_mpv->propertyDouble(QStringLiteral("playlist-pos"), -1)),
        static_cast<int>(m_mpv->propertyDouble(QStringLiteral("playlist-count"), 0)),
        m_mpv->property(QStringLiteral("loop-file")).toString() != QLatin1String("no")
            && m_mpv->property(QStringLiteral("loop-file")).toString() != QLatin1String("false"),
        m_mpv->property(QStringLiteral("loop-playlist")).toString() != QLatin1String("no")
            && m_mpv->property(QStringLiteral("loop-playlist")).toString() != QLatin1String("false"));
    if (!done)
        return;
    m_endHandled = true;
    if (m_endAction == EndAction::Nothing)
        m_player->stop(false);   // back to the logo, bar empty, playlist kept
    else
        performEndAction();
}

void MainWindow::performEndAction() {
    switch (m_endAction) {
    case EndAction::Nothing:
        break;
    case EndAction::ClosePlayback:
        m_player->stop();
        break;
    case EndAction::Exit:
        close();
        break;
    case EndAction::Suspend:
    case EndAction::PowerOff:
        startPowerCountdown();
        break;
    }
}

void MainWindow::startPowerCountdown() {
    m_powerLeft = 30;
    m_osd->showMessage(tr("%1 in %2 s — press any key or click to cancel")
                           .arg(endActionLabel(m_endAction)).arg(m_powerLeft), 1500);
    m_powerTimer->start();
}

void MainWindow::cancelPowerCountdown(const QString& why) {
    if (!m_powerTimer->isActive())
        return;
    m_powerTimer->stop();
    setEndAction(EndAction::Nothing, false);
    m_osd->showMessage(why, 2500);
}

// logind via the system bus. Test builds: KP_DRY_POWER=1 only logs.
void MainWindow::firePowerAction() {
    const QString method = m_endAction == EndAction::PowerOff ? QStringLiteral("PowerOff")
                                                              : QStringLiteral("Suspend");
    setEndAction(EndAction::Nothing, false);
#ifdef KP_DEV_HOOKS
    if (qEnvironmentVariableIsSet("KP_DRY_POWER")) {
        qWarning().noquote() << "[kettle] dry run: would call login1" << method;
        m_osd->showMessage(tr("(dry run) %1").arg(method), 2500);
        return;
    }
#endif
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.login1"), QStringLiteral("/org/freedesktop/login1"),
        QStringLiteral("org.freedesktop.login1.Manager"), method);
    msg << true;   // interactive: let polkit ask if needed
    QDBusConnection::systemBus().asyncCall(msg);
}

// ---- tray (opt-in; KDE's media applet already covers transport via MPRIS) ----
void MainWindow::updateTray() {
    const bool want = m_config.trayIcon() && QSystemTrayIcon::isSystemTrayAvailable();
    if (!want) {
        delete m_tray;
        m_tray = nullptr;
        return;
    }
    if (m_tray)
        return;
    m_tray = new QSystemTrayIcon(QApplication::windowIcon(), this);
    m_tray->setToolTip(windowTitle());
    auto* menu = new QMenu(this);
    menu->addAction(tr("Play / Pause"), this, [this] { m_player->playPause(); });
    menu->addAction(tr("Previous"), this, [this] { m_player->prev(); });
    menu->addAction(tr("Next"), this, [this] { m_player->next(); });
    menu->addAction(tr("Stop"), this, [this] { m_player->stop(); });
    menu->addSeparator();
    menu->addAction(tr("Show / Hide"), this, [this] { toggleShown(); });
    menu->addAction(tr("Exit"), this, [this] { close(); });
    m_tray->setContextMenu(menu);
    connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
        if (r == QSystemTrayIcon::Trigger)
            toggleShown();
    });
    m_tray->show();
}

void MainWindow::toggleShown() {
    if (isVisible() && !isMinimized()) {
        hide();
    } else {
        showNormal();
        raise();
        activateWindow();
    }
}

// Thumbnails only for local files (decoding network streams twice is costly).
void MainWindow::refreshThumbnailSource() {
    const QString path = m_player->currentPath();
    const bool local = !path.isEmpty() && QFileInfo(path).isFile();
    m_thumbsActive = m_config.seekThumbnails() && local;
    m_bottom->seekBar()->setTimeTipEnabled(!m_thumbsActive);
    m_thumbPopup->clearImage();
    m_thumbPopup->hide();
    m_thumbs->setFile(m_thumbsActive ? path : QString());
}

// ---- title ------------------------------------------------------------------
void MainWindow::updateTitle() {
    const QString path = m_player->currentPath();
    const bool idle = path.isEmpty() || m_mpvIdle;   // mpv may still report the old path
    QString title = m_titleOverride;
    if (title.isEmpty() && !idle)
        title = m_player->mediaTitle();
    m_titleBar->setTitle(title);
    const QString suffix = QFileInfo(path).suffix();
    m_titleBar->setFileType(idle || suffix.size() > 5 ? QString() : suffix);
    setWindowTitle(title.isEmpty() ? QStringLiteral("KettlePlayer")
                                   : QStringLiteral("%1 — KettlePlayer").arg(title));
    if (m_tray)
        m_tray->setToolTip(windowTitle());
}

// ---- dialogs ----------------------------------------------------------------
// A user opening content: a single local media file brings its folder siblings
// along per the "When files opened" setting (PotPlayer behaviour).
void MainWindow::openUserContent(const QStringList& items, const QString& intro) {
    if (items.isEmpty())
        return;
    const auto mode = static_cast<FolderMode>(m_config.folderMode());
    if (items.size() == 1 && mode != FolderMode::SelectedOnly && QFileInfo(items.first()).isFile()
        && mediaCategory(items.first()) != 0) {
        m_lastContent = items;
        Siblings s = siblingsFor(items.first(), mode);
        if (!intro.isEmpty())
            s.files.insert(s.index, intro);   // plays first, the opened file next
        m_player->openWithSiblings(s);
        return;
    }
    const QStringList playable = playableItems(items);
    if (playable.isEmpty()) {             // nothing to play: leave playback alone
        if (!intro.isEmpty())
            m_player->open({intro});
        return;
    }
    m_lastContent = items;
    m_player->open(intro.isEmpty() ? playable : QStringList{intro} + playable);
}

QStringList MainWindow::playableItems(const QStringList& items) {
    const ExpandedItems e = expandForPlaylist(items);
    const auto name = [](const QString& p) {
        const QFileInfo fi(p);
        return fi.fileName().isEmpty() ? p : fi.fileName();
    };
    if (e.items.isEmpty()) {
        if (items.size() == 1 && QFileInfo(items.first()).isDir())
            m_osd->showMessage(tr("No video or audio files in “%1”").arg(name(items.first())), 3000);
        else if (e.skipped.size() == 1)
            m_osd->showMessage(tr("“%1” isn't a video or audio file").arg(name(e.skipped.first())), 3000);
        else
            m_osd->showMessage(tr("Nothing to play: no video or audio files"), 3000);
    } else if (e.truncated) {
        m_osd->showMessage(tr("Added the first %1 files only").arg(e.items.size()), 3000);
    } else if (e.skipped.size() == 1) {
        m_osd->showMessage(tr("Skipped “%1”: not a video or audio file").arg(name(e.skipped.first())), 3000);
    } else if (e.skipped.size() > 1) {
        m_osd->showMessage(tr("Skipped %1 files that aren't video or audio").arg(e.skipped.size()), 3000);
    }
    return e.items;
}

bool MainWindow::currentHasNoVideo() const {
    const QVariant v = m_mpv->property(QStringLiteral("vid"));
    return !v.isValid() || (v.typeId() == QMetaType::Bool && !v.toBool())
           || v.toString() == QLatin1String("no");
}

void MainWindow::updateIdleScreen() {
    m_idleScreen->setVisible(m_mpvIdle || m_audioOnly);
}

QString MainWindow::prepareIntro() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString path = dir + QStringLiteral("/kettleplayer.mp3");
    QFile src(QStringLiteral(":/sounds/kettleplayer.mp3"));
    QFile dst(path);
    if (!QDir().mkpath(dir) || !src.open(QIODevice::ReadOnly)
        || !dst.open(QIODevice::WriteOnly | QIODevice::Truncate)
        || dst.write(src.readAll()) != src.size())
        return {};
    m_introPath = path;
    return path;
}

void MainWindow::openFilesDialog() {
    const QStringList files = QFileDialog::getOpenFileNames(
        this, tr("Open File(s)"),
        QStandardPaths::writableLocation(QStandardPaths::MoviesLocation),
        tr("Media files (*.mkv *.mp4 *.MP4 *.avi *.webm *.mov *.MOV *.ts *.m2ts *.flv "
           "*.wmv *.mpg *.mpeg *.m4v *.mp3 *.flac *.opus *.ogg *.wav *.m4a);;"
           "All files (*)"));
    openUserContent(files);
}

void MainWindow::openFolderDialog() {
    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("Open Folder"),
        QStandardPaths::writableLocation(QStandardPaths::MoviesLocation));
    if (!dir.isEmpty())
        openUserContent({dir});
}

void MainWindow::openUrlDialog() {
    bool ok = false;
    const QString url = QInputDialog::getText(this, tr("Open URL"), tr("Address:"),
                                              QLineEdit::Normal, QString(), &ok);
    if (ok && !url.trimmed().isEmpty()) {
        m_player->open({url.trimmed()});
        m_lastContent = {url.trimmed()};
    }
}

void MainWindow::loadSubtitleDialog() {
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Load Subtitle"),
        QFileInfo(m_player->currentPath()).absolutePath(),
        tr("Subtitles (*.srt *.SRT *.ass *.ssa *.sub *.vtt *.smi *.sup);;All files (*)"));
    if (!file.isEmpty())
        m_player->loadSubtitle(file);
}

void MainWindow::downloadSubtitlesDialog() {
    const QString path = m_player->currentPath();
    if (path.isEmpty()) {
        m_osd->showMessage(tr("Open a video first"), 1500);
        return;
    }
    if (m_subDownload)
        m_subDownload->close();          // one at a time, always for the current file
    auto* dlg = new SubtitleDownloadDialog(&m_config, path, m_player->mediaTitle(), this);
    connect(dlg, &SubtitleDownloadDialog::subtitleSaved, this,
            [this, path](const QString& sub) {
                if (m_player->currentPath() == path)   // still the same video
                    m_player->loadSubtitle(sub);
            });
    connect(dlg, &SubtitleDownloadDialog::openPreferences, this, [this, dlg] {
        openPreferences(PreferencesDialog::SubtitlesTab);   // modal
        if (m_subDownload == dlg)
            dlg->settingsChanged();
    });
    m_subDownload = dlg;
    dlg->show();
}

// ---- Whisper speech-to-subtitles ------------
void MainWindow::toggleWhisper() {
    if (m_whisper->isRunning()) {
        m_whisper->stop();
        m_osd->showMessage(tr("Whisper stopped"), 1500);
        return;
    }
    startWhisper();
}

void MainWindow::startWhisper() {
    const QString path = m_player->currentPath();
    if (path.isEmpty()) {
        m_osd->showMessage(tr("Open a video first"), 1500);
        return;
    }
    if (!m_player->hasAudio()) {
        m_osd->showMessage(tr("This file has no audio"), 2000);
        return;
    }
    auto needPackage = [this](const QString& what, const QString& cmd) {
        QMessageBox box(QMessageBox::Information, tr("Whisper"),
                        tr("%1 isn't installed. Install it once with:").arg(what), QMessageBox::Close, this);
        box.setInformativeText(QStringLiteral("<pre>%1</pre>").arg(cmd.toHtmlEscaped()));
        QPushButton* copy = box.addButton(tr("Copy Command"), QMessageBox::ActionRole);
        box.exec();
        if (box.clickedButton() == copy)
            QGuiApplication::clipboard()->setText(cmd);
    };
    if (WhisperService::serverBinary().isEmpty()) {
        needPackage(tr("Whisper"), QStringLiteral("sudo apt install whisper.cpp-tools libggml0-backend-vulkan"));
        return;
    }
    if (WhisperService::ffmpegBinary().isEmpty()) {
        needPackage(tr("FFmpeg"), QStringLiteral("sudo apt install ffmpeg"));
        return;
    }
    QString modelId = m_config.whisperModel();
    if (!whisperModel(modelId))
        modelId = QStringLiteral("small");
    const WhisperModel* model = whisperModel(modelId);
    QList<WhisperModel> missing;
    if (!whisperModelInstalled(whisperVadModel()))
        missing << whisperVadModel();
    if (!whisperModelInstalled(*model))
        missing << *model;
    if (!missing.isEmpty()) {
        qint64 total = 0;
        for (const WhisperModel& m : missing) total += m.bytes;
        const auto answer = QMessageBox::question(
            this, tr("Whisper"),
            tr("Whisper needs its speech model “%1”. Download it (%2 in total) from Hugging Face?\n\n"
               "It is saved in %3 and only downloaded once. Other models: Preferences → Subtitles.")
                .arg(model->label, formatBytes(total), QDir::toNativeSeparators(whisperModelsDir())),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Yes);
        if (answer == QMessageBox::Yes)
            downloadWhisperModels(missing);
        return;
    }
    WhisperService::Job job;
    job.mediaPath = path;
    job.audioStream = m_player->selectedAudioStream();
    job.duration = m_mpv->propertyDouble(QStringLiteral("duration"), 0.0);
    job.modelPath = whisperModelPath(*model);
    job.vadModelPath = whisperModelPath(whisperVadModel());
    job.language = m_config.whisperLanguage();
    job.fallbackDir = QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation))
                          .filePath(QStringLiteral("subtitles"));
    m_osd->showMessage(tr("Whisper: loading the speech model…"), 2000);
    m_whisper->start(job, m_mpv->propertyDouble(QStringLiteral("time-pos"), 0.0));
}

void MainWindow::downloadWhisperModels(QList<WhisperModel> models) {
    if (models.isEmpty()) {
        startWhisper();                               // all there: carry on with what was asked
        return;
    }
    if (m_modelDl)
        return;
    const WhisperModel model = models.takeFirst();
    m_modelDl = new ModelDownloader(this);
    auto* progress = new QProgressDialog(tr("Downloading “%1”…").arg(model.label),
                                         tr("Cancel"), 0, 1000, this);
    progress->setWindowTitle(tr("Whisper"));
    progress->setWindowModality(Qt::NonModal);        // keep watching meanwhile
    progress->setMinimumDuration(0);
    progress->setAttribute(Qt::WA_DeleteOnClose);
    progress->setValue(0);
    connect(m_modelDl, &ModelDownloader::progress, progress, [progress, model](qint64 got, qint64 total) {
        progress->setValue(total > 0 ? int(got * 1000 / total) : 0);
        progress->setLabelText(tr("Downloading “%1”… %2 of %3")
                                   .arg(model.label, formatBytes(got), formatBytes(total)));
    });
    connect(progress, &QProgressDialog::canceled, this, [this, progress] {
        if (m_modelDl) {
            m_modelDl->cancel();
            m_modelDl->deleteLater();
            m_modelDl = nullptr;
        }
        progress->close();
    });
    connect(m_modelDl, &ModelDownloader::finished, this, [this, progress, models](bool ok, const QString& err) {
        progress->disconnect(this);
        progress->close();
        m_modelDl->deleteLater();
        m_modelDl = nullptr;
        if (!ok) {
            QMessageBox::warning(this, tr("Whisper"), err);
            return;
        }
        downloadWhisperModels(models);                // next one, then start
    });
    progress->show();
    m_modelDl->start(model);
}

void MainWindow::reopenLast() {
    if (!m_lastContent.isEmpty())
        m_player->open(playableItems(m_lastContent));
}

void MainWindow::applyPreset(const QString& name) {
    if (!m_config.loadPreset(name)) {
        m_osd->showMessage(tr("Preset not found: %1").arg(name), 2500);
        return;
    }
    applySettings();
    reloadHotkeys();
    m_player->setRepeatMode(static_cast<PlayerController::RepeatMode>(m_config.repeatMode()), false);
    m_player->setShuffle(m_config.shuffle(), false);
    m_osd->showMessage(tr("Preset: %1").arg(name), 2000);
}

void MainWindow::savePresetDialog() {
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Save Preset"),
        tr("Save the current settings as preset:"), QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || name.isEmpty())
        return;
    if (!ConfigStore::isValidPresetName(name)) {
        m_osd->showMessage(tr("Invalid preset name (letters, digits, space . ( ) + - _)"), 3000);
        return;
    }
    m_osd->showMessage(m_config.savePreset(name) ? tr("Preset saved: %1").arg(name)
                                                 : tr("Could not save preset"), 2000);
}

void MainWindow::openPreferences(int tab) {
    PreferencesDialog dlg(&m_config, &m_hotkeys, this);
    dlg.setCurrentTab(PreferencesDialog::Tab(tab));
    connect(&dlg, &PreferencesDialog::settingsApplied, this, [this] { applySettings(); });
    connect(&dlg, &PreferencesDialog::keymapChanged, this, [this] { reloadHotkeys(); });
    dlg.exec();
}

void MainWindow::applySettings() {
    for (const MouseSlotInfo& i : mouseSlots())
        m_mouseActions.insert(int(i.slot), m_config.mouseAction(i.slot));
    m_mouseSeek = m_config.seekMouse();
    m_dragWindow = m_config.dragWindowByVideo();
    m_player->setKeyframeSeek(m_config.seekKeyframes());
    m_player->setSeekSteps(m_config.seekSmall(), m_config.seekMedium(), m_config.seekLarge());
    m_inhibitor->setEnabled(m_config.preventScreensaver());
    refreshThumbnailSource();
    updateTray();
    m_mpv->setProperty(QStringLiteral("hwdec"), m_config.hwdecMode());
    m_mpv->setProperty(QStringLiteral("audio-device"), m_config.audioDevice());
    m_mpv->setProperty(QStringLiteral("sub-scale"), m_config.defaultSubScale());
    m_mpv->setProperty(QStringLiteral("screenshot-directory"), m_config.screenshotDir());

    // Diagnostics: KP_MPV_OPTS="hwdec=no,profile=fast" overrides engine options.
    const QString extra = qEnvironmentVariable("KP_MPV_OPTS");
    for (const QString& kv : extra.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const int eq = kv.indexOf(QLatin1Char('='));
        if (eq > 0)
            m_mpv->setProperty(kv.left(eq).trimmed(), kv.mid(eq + 1).trimmed());
    }
}

void MainWindow::closeEvent(QCloseEvent* e) {
    m_player->saveCheckpointNow();
    m_config.setVolume(m_player->volume());
    m_config.setMuted(m_player->muted());
    if (!m_fullscreen)
        m_config.setWindowGeometry(saveGeometry());
    QMainWindow::closeEvent(e);
}

// ---- panels -----------------------------------------------------------------
void MainWindow::togglePlaylist() {
    const bool show = !m_playlist->isVisible();
    if (!show && m_playlist->isAncestorOf(QApplication::focusWidget()))
        QApplication::focusWidget()->clearFocus();   // keys go back to the player
    m_playlist->setVisible(show);
}

void MainWindow::toggleControlPanel() {
    const bool show = !m_controlPanel->isVisible();
    m_controlPanel->setVisible(show);
    if (show)
        m_controlPanel->refresh();
}

// ---- window / fullscreen ----------------------------------------------------
void MainWindow::toggleFullscreen(bool stretch) {
    if (m_fullscreen) {
        exitFullscreen();
        return;
    }
    m_mpv->setProperty(QStringLiteral("keepaspect"), !stretch);
    m_fullscreen = true;
    applyFullscreenChrome(true);
    showFullScreen();
    revealControls();
}

void MainWindow::exitFullscreen() {
    if (!m_fullscreen)
        return;
    m_fullscreen = false;
    m_mpv->setProperty(QStringLiteral("keepaspect"), true);
    applyFullscreenChrome(false);
    showNormal();
}

// Windowed: title bar + bottom panel in the layout (always visible, PotPlayer
// default). Fullscreen: title bar hidden, bottom panel floats over the video.
void MainWindow::applyFullscreenChrome(bool fullscreen) {
    m_titleBar->setVisible(!fullscreen);
    if (fullscreen) {
        m_bodyLayout->removeWidget(m_bottom);
        m_bottom->setParent(m_mpv);
        m_bottom->show();
        m_bottom->raise();
    } else {
        m_bottom->setParent(m_body);
        m_bodyLayout->addWidget(m_bottom);
        m_bottom->show();
    }
    positionOverlays();
}

void MainWindow::toggleMaximize() {
    if (m_fullscreen)
        return;
    if (isMaximized()) showNormal(); else showMaximized();
}

QSize MainWindow::videoSize() const {
    const int w = static_cast<int>(m_mpv->propertyDouble(QStringLiteral("dwidth")));
    const int h = static_cast<int>(m_mpv->propertyDouble(QStringLiteral("dheight")));
    if (w > 0 && h > 0)
        return {w, h};
    return m_mpv->size();
}

void MainWindow::setWindowScale(double factor) {
    if (m_fullscreen)
        exitFullscreen();
    if (isMaximized())
        showNormal();
    const QSize vid = videoSize();
    const QSize target(static_cast<int>(vid.width() * factor),
                       static_cast<int>(vid.height() * factor));
    const QSize chrome = size() - m_mpv->size();   // title + bottom bar + docks
    resize(target + chrome);
    m_osd->showMessage(QStringLiteral("%1%").arg(static_cast<int>(factor * 100)));
}

void MainWindow::setWindowMaximized() {
    if (m_fullscreen)
        exitFullscreen();
    showMaximized();
}

void MainWindow::changeEvent(QEvent* e) {
    if (e->type() == QEvent::WindowStateChange) {
        m_titleBar->setMaximized(isMaximized());
        if (isMinimized() && m_tray)
            QTimer::singleShot(0, this, [this] { hide(); });   // minimize to tray
    }
    QMainWindow::changeEvent(e);
}

void MainWindow::showPlaybackInfo() {
    const QString hw = m_player->hwdecCurrent();
    const QString vf = m_mpv->property(QStringLiteral("video-format")).toString();
    const QString vp = QStringLiteral("%1x%2").arg(
        m_mpv->property(QStringLiteral("video-params/w")).toInt()).arg(
        m_mpv->property(QStringLiteral("video-params/h")).toInt());
    const QString ac = m_mpv->property(QStringLiteral("audio-codec-name")).toString();
    const QString info = tr("%1\nVideo: %2 %3   Audio: %4   Decoder: %5")
        .arg(m_player->mediaTitle())
        .arg(vf.isEmpty() ? QStringLiteral("—") : vf.toUpper(), vp)
        .arg(ac.isEmpty() ? QStringLiteral("—") : ac.toUpper())
        .arg(hw.isEmpty() || hw == QLatin1String("no") ? tr("software") : hw);
    m_osd->showMessage(info, 4000);
}

// Shift+Del (PotPlayer): move files to the trash — the selected playlist
// entries while the playlist is shown, else the playing file. Asks first; a
// file that can't go to the trash is never deleted outright.
void MainWindow::trashFiles() {
    const QStringList files = m_playlist->playlistFiles();
    const QList<int> sel = m_playlist->isVisible() ? m_playlist->selectedRows() : QList<int>{};
    const int cur = m_mpv->property(QStringLiteral("playlist-pos")).toInt();
    const QList<int> rows = trashRows(files, sel, cur, !sel.isEmpty());
    if (rows.isEmpty()) {
        m_osd->showMessage(tr("Nothing to move to the trash"));
        return;
    }
    auto localPath = [&files](int r) {
        const QString f = files.at(r);
        return f.startsWith(QStringLiteral("file://")) ? QUrl(f).toLocalFile() : f;
    };
    QString question;
    if (rows.size() == 1) {
        question = tr("Move \u201c%1\u201d to the trash?").arg(QFileInfo(localPath(rows.first())).fileName());
    } else {
        QStringList names;
        for (int i = rows.size() - 1; i >= 0 && names.size() < 8; --i)
            names << QFileInfo(localPath(rows.at(i))).fileName();
        question = tr("Move these %1 files to the trash?").arg(rows.size()) + QStringLiteral("\n\n")
                   + names.join(QLatin1Char('\n')) + (rows.size() > names.size() ? QStringLiteral("\n…") : QString());
    }
    QMessageBox box(QMessageBox::Question, tr("Move to Trash"), question, QMessageBox::Cancel, this);
    QPushButton* yes = box.addButton(tr("Move to Trash"), QMessageBox::AcceptRole);
    box.setDefaultButton(yes);
    box.exec();
    if (box.clickedButton() != yes)
        return;
    int moved = 0;
    QStringList failed;
    for (int r : rows) {                      // highest row first: indices stay valid
        const QString path = localPath(r);
        if (kp::moveToTrash(path)) {
            m_mpv->command({QStringLiteral("playlist-remove"), QString::number(r)});
            ++moved;
        } else {
            failed << QFileInfo(path).fileName();
        }
    }
    if (moved)
        m_osd->showMessage(moved == 1 ? tr("Moved to the trash") : tr("Moved %1 files to the trash").arg(moved));
    if (!failed.isEmpty())
        QMessageBox::warning(this, tr("Move to Trash"),
            tr("These files couldn't be moved to the trash (the drive may not have one, or they're "
               "read-only). Nothing was deleted:\n\n%1").arg(failed.join(QLatin1Char('\n'))));
}

// Shift+Tab: just where you are.
void MainWindow::showShortInfo() {
    const double pos = m_mpv->property(QStringLiteral("time-pos")).toDouble();
    const double dur = m_mpv->property(QStringLiteral("duration")).toDouble();
    auto hms = [](double s) {
        const qint64 t = qMax<qint64>(0, qint64(s));
        return QStringLiteral("%1:%2:%3").arg(t / 3600, 2, 10, QLatin1Char('0'))
            .arg(t / 60 % 60, 2, 10, QLatin1Char('0')).arg(t % 60, 2, 10, QLatin1Char('0'));
    };
    QString line = hms(pos);
    if (dur > 0)
        line += QStringLiteral(" / %1  (%2%)").arg(hms(dur)).arg(qRound(100.0 * pos / dur));
    m_osd->showMessage(m_player->mediaTitle() + QLatin1Char('\n') + line, 2500);
}

// G: jump to a time typed as hh:mm:ss(.ms), mm:ss or seconds.
void MainWindow::jumpToTimeDialog() {
    if (m_player->currentPath().isEmpty())
        return;
    const double dur = m_mpv->property(QStringLiteral("duration")).toDouble();
    const qint64 now = qint64(m_mpv->property(QStringLiteral("time-pos")).toDouble());
    const QString current = QStringLiteral("%1:%2:%3").arg(now / 3600, 2, 10, QLatin1Char('0'))
        .arg(now / 60 % 60, 2, 10, QLatin1Char('0')).arg(now % 60, 2, 10, QLatin1Char('0'));
    QInputDialog dlg(this);
    dlg.setWindowTitle(tr("Jump to Time"));
    dlg.setLabelText(tr("Time (hh:mm:ss, mm:ss or seconds):"));
    dlg.setTextValue(current);
    QTimer::singleShot(0, &dlg, [&dlg] {          // typing replaces the current time
        if (auto* edit = dlg.findChild<QLineEdit*>())
            edit->selectAll();
    });
    if (dlg.exec() != QDialog::Accepted)
        return;
    const QString text = dlg.textValue();
    const std::optional<double> t = parseTimeSpec(text.trimmed());
    if (!t || *t < 0 || (dur > 0 && *t > dur)) {
        m_osd->showMessage(tr("Not a time in this file: %1").arg(text.trimmed()));
        return;
    }
    m_mpv->command({QStringLiteral("seek"), QString::number(*t, 'f', 3), QStringLiteral("absolute")});
}

// ---- menus ------------------------------------------------------------------
static void addTrackItems(QMenu* menu, MpvWidget* mpv, const QString& type,
                          const QString& prop);

void MainWindow::showContextMenu(const QPoint& globalPos) {
    QMenu menu(this);
    menu.addAction(tr("Open File(s)…\tF3"), this, [this] { openFilesDialog(); });
    menu.addAction(tr("Open Folder…\tF2"), this, [this] { openFolderDialog(); });
    menu.addAction(tr("Open URL…\tCtrl+U"), this, [this] { openUrlDialog(); });
    QMenu* recent = menu.addMenu(tr("Recent Files"));
    const QStringList recentList = m_config.recentFiles();
    for (const QString& r : recentList) {
        const bool url = r.contains(QStringLiteral("://"));
        QAction* a = recent->addAction(url ? r : QFileInfo(r).fileName(), this,
                                       [this, r] { openUserContent({r}); });
        a->setToolTip(r);
        if (!url && !QFileInfo::exists(r))
            a->setEnabled(false);   // e.g. unmounted drive
    }
    if (recentList.isEmpty())
        recent->addAction(tr("(empty)"))->setEnabled(false);
    else {
        recent->addSeparator();
        recent->addAction(tr("Clear List"), this, [this] { m_config.clearRecent(); });
    }
    menu.addSeparator();
    menu.addAction(tr("Play / Pause\tSpace"), this, [this] { m_player->playPause(); });
    menu.addAction(tr("Stop\tF4"), this, [this] { m_player->stop(); });
    menu.addSeparator();
    QMenu* subs = menu.addMenu(tr("Subtitles"));
    subs->addAction(tr("Load Subtitle…\tAlt+O"), this, [this] { loadSubtitleDialog(); });
    subs->addAction(tr("Download Subtitles…"), this, [this] { downloadSubtitlesDialog(); });
    subs->addAction(m_whisper->isRunning() ? tr("Stop Whisper") : tr("Generate with Whisper"),
                    this, [this] { toggleWhisper(); });
    subs->addAction(tr("Show / Hide\tAlt+H"), this, [this] { m_player->toggleSubtitles(); });
    subs->addAction(tr("Cycle Subtitle\tAlt+L"), this, [this] { m_player->cycleSubtitle(); });
    QMenu* streams = menu.addMenu(tr("Tracks"));
    streams->addAction(tr("Cycle Video\tAlt+V"), this, [this] { m_player->cycleVideo(); });
    streams->addAction(tr("Cycle Audio\tAlt+A"), this, [this] { m_player->cycleAudio(); });
    QMenu* video = menu.addMenu(tr("Video"));
    video->addAction(tr("Rotate 90°\tAlt+K"), this, [this] { m_player->cycleRotation(); });
    video->addAction(tr("Flip Horizontal\tCtrl+Z"), this, [this] { m_player->toggleFlip(true); });
    video->addAction(tr("Flip Vertical\tCtrl+P"), this, [this] { m_player->toggleFlip(false); });
    video->addSeparator();
    video->addAction(tr("Zoom In\tNum 9"), this, [this] { m_player->zoomStep(+0.1); });
    video->addAction(tr("Zoom Out\tNum 1"), this, [this] { m_player->zoomStep(-0.1); });
    video->addAction(tr("Original Size && Position\tNum 5"), this, [this] { m_player->resetFrame(); });
    video->addSeparator();
    video->addAction(tr("Cycle Aspect Ratio\tCtrl+F6"), this, [this] { m_player->cycleAspect(); });
    video->addAction(tr("Deinterlace: Auto / On / Off\tCtrl+I"), this, [this] { m_player->cycleDeinterlace(); });
    QAction* hw = video->addAction(tr("Hardware Decoding"), this,
                                   [this] { m_player->toggleHwdec(m_config.hwdecMode()); });
    hw->setCheckable(true);
    hw->setChecked(m_player->hardwareDecoding());
    QMenu* audio = menu.addMenu(tr("Audio"));
    QMenu* dev = audio->addMenu(tr("Output Device"));
    const QString curDev = m_mpv->property(QStringLiteral("audio-device")).toString();
    for (const QVariant& dv : m_mpv->property(QStringLiteral("audio-device-list")).toList()) {
        const QVariantMap d = dv.toMap();
        const QString name = d.value(QStringLiteral("name")).toString();
        const QString desc = d.value(QStringLiteral("description")).toString();
        QAction* a = dev->addAction(desc.isEmpty() ? name : desc, this, [this, name, desc] {
            m_player->setAudioDevice(name, desc);
            m_config.setAudioDevice(name);
        });
        a->setCheckable(true);
        a->setChecked(name == curDev);
    }
    QMenu* at = audio->addMenu(tr("Audio Track"));
    addTrackItems(at, m_mpv, QStringLiteral("audio"), QStringLiteral("aid"));
    audio->addAction(tr("Mute\tM"), this, [this] { m_player->toggleMute(); });
    audio->addAction(tr("Sync +0.1 s\tShift+."), this, [this] { m_player->adjustAudioDelay(+0.1); });
    audio->addAction(tr("Sync −0.1 s\tShift+,"), this, [this] { m_player->adjustAudioDelay(-0.1); });
    QMenu* jump = menu.addMenu(tr("Jump"));
    jump->addAction(tr("Jump to Time…\tG"), this, [this] { jumpToTimeDialog(); });
    jump->addAction(tr("Previous Keyframe\tCtrl+Shift+Left"), this, [this] { m_dispatch->dispatch(Command::PrevKeyframe); });
    jump->addAction(tr("Next Keyframe\tCtrl+Shift+Right"), this, [this] { m_dispatch->dispatch(Command::NextKeyframe); });
    jump->addSeparator();
    QAction* kf = jump->addAction(tr("Use Keyframes for Time Jumps"), this, [this](bool on) {
        m_config.setSeekKeyframes(on);
        m_player->setKeyframeSeek(on);
        m_osd->showMessage(on ? tr("Time jumps: to keyframes (fast)") : tr("Time jumps: exact"));
    });
    kf->setCheckable(true);
    kf->setChecked(m_player->keyframeSeek());
    QMenu* ab = menu.addMenu(tr("A-B Repeat"));
    ab->addAction(tr("Set Point A\t["), this, [this] { m_player->abSetA(); });
    ab->addAction(tr("Set Point B\t]"), this, [this] { m_player->abSetB(); });
    ab->addAction(tr("Clear\t\\"), this, [this] { m_player->abClear(); });
    menu.addSeparator();
    QMenu* rep = menu.addMenu(tr("Repeat / Shuffle"));
    const auto curRep = m_player->repeatMode();
    for (auto [mode, label] : {std::pair{PlayerController::RepeatMode::Off, tr("Repeat off")},
                               std::pair{PlayerController::RepeatMode::Playlist, tr("Repeat playlist")},
                               std::pair{PlayerController::RepeatMode::One, tr("Repeat current item")}}) {
        QAction* a = rep->addAction(label, this, [this, mode] { m_player->setRepeatMode(mode); });
        a->setCheckable(true);
        a->setChecked(curRep == mode);
    }
    rep->addSeparator();
    QAction* sh = rep->addAction(tr("Shuffle"), this, [this] { m_player->setShuffle(!m_player->shuffle()); });
    sh->setCheckable(true);
    sh->setChecked(m_player->shuffle());
    QMenu* end = menu.addMenu(tr("When Playlist Ends"));
    for (EndAction a : {EndAction::Nothing, EndAction::ClosePlayback, EndAction::Exit,
                        EndAction::Suspend, EndAction::PowerOff}) {
        QAction* act = end->addAction(endActionLabel(a), this, [this, a] { setEndAction(a); });
        act->setCheckable(true);
        act->setChecked(m_endAction == a);
    }
    end->addSeparator();
    end->addAction(tr("Cycle\tCtrl+Alt+A"), this, [this] { setEndAction(nextEndAction(m_endAction)); });
    QAction* pl = menu.addAction(tr("Playlist\tF6"), this, [this] { togglePlaylist(); });
    pl->setCheckable(true); pl->setChecked(m_playlist->isVisible());
    QAction* cp = menu.addAction(tr("Control Panel\tF7"), this, [this] { toggleControlPanel(); });
    cp->setCheckable(true); cp->setChecked(m_controlPanel->isVisible());
    menu.addAction(tr("Fullscreen\tEnter"), this, [this] { toggleFullscreen(false); });
    menu.addAction(tr("Playback Info\tTab"), this, [this] { showPlaybackInfo(); });
    menu.addSeparator();
    QMenu* presets = menu.addMenu(tr("Presets"));
    const QStringList names = m_config.presetNames();
    for (const QString& n : names)
        presets->addAction(n, this, [this, n] { applyPreset(n); });
    if (!names.isEmpty())
        presets->addSeparator();
    presets->addAction(tr("Save Current Settings as Preset…"), this, [this] { savePresetDialog(); });
    if (!names.isEmpty()) {
        QMenu* del = presets->addMenu(tr("Delete Preset"));
        for (const QString& n : names)
            del->addAction(n, this, [this, n] { m_config.deletePreset(n); });
    }
    menu.addAction(tr("Preferences…\tF5"), this, [this] { openPreferences(); });
    menu.addAction(tr("Exit\tAlt+F4"), this, [this] { close(); });
    menu.exec(globalPos);
}

// Track list → checkable menu items of one type ("sub" / "audio" / "video").
static void addTrackItems(QMenu* menu, MpvWidget* mpv, const QString& type,
                          const QString& prop) {
    const QVariantList tracks = mpv->property(QStringLiteral("track-list")).toList();
    int n = 0;
    for (const QVariant& tv : tracks) {
        const QVariantMap t = tv.toMap();
        if (t.value(QStringLiteral("type")).toString() != type)
            continue;
        const int id = t.value(QStringLiteral("id")).toInt();
        QString label = t.value(QStringLiteral("title")).toString();
        const QString lang = t.value(QStringLiteral("lang")).toString();
        const QString codec = t.value(QStringLiteral("codec")).toString().toUpper();
        if (label.isEmpty())
            label = QObject::tr("Track %1").arg(id);
        if (!lang.isEmpty())
            label += QStringLiteral(" [%1]").arg(lang);
        if (!codec.isEmpty())
            label += QStringLiteral("  %1").arg(codec);
        if (t.value(QStringLiteral("external")).toBool())
            label += QObject::tr("  (external)");
        QAction* a = menu->addAction(label, mpv, [mpv, prop, id] {
            mpv->setProperty(prop, id);
        });
        a->setCheckable(true);
        a->setChecked(t.value(QStringLiteral("selected")).toBool());
        ++n;
    }
    if (n == 0)
        menu->addAction(QObject::tr("(none)"))->setEnabled(false);
}

void MainWindow::showSubtitleMenu(const QPoint& globalPos) {
    QMenu menu(this);
    QAction* off = menu.addAction(tr("Off"), this, [this] {
        m_mpv->setProperty(QStringLiteral("sid"), QStringLiteral("no"));
    });
    off->setCheckable(true);
    off->setChecked(m_mpv->property(QStringLiteral("sid")).toString() == QLatin1String("no"));
    addTrackItems(&menu, m_mpv, QStringLiteral("sub"), QStringLiteral("sid"));
    menu.addSeparator();
    menu.addAction(tr("Load Subtitle…\tAlt+O"), this, [this] { loadSubtitleDialog(); });
    menu.addAction(tr("Download Subtitles…"), this, [this] { downloadSubtitlesDialog(); });
    menu.addAction(m_whisper->isRunning() ? tr("Stop Whisper") : tr("Generate with Whisper"),
                   this, [this] { toggleWhisper(); });
    menu.addAction(tr("Sync +0.1 s\t."), this, [this] { m_player->adjustSubDelay(+0.1); });
    menu.addAction(tr("Sync −0.1 s\t,"), this, [this] { m_player->adjustSubDelay(-0.1); });
    menu.addAction(tr("Larger\tAlt+PgUp"), this, [this] { m_player->subScaleStep(true); });
    menu.addAction(tr("Smaller\tAlt+PgDown"), this, [this] { m_player->subScaleStep(false); });
    menu.exec(globalPos - QPoint(0, menu.sizeHint().height()));
}

void MainWindow::showStreamMenu(const QPoint& globalPos) {
    QMenu menu(this);
    QMenu* audio = menu.addMenu(tr("Audio"));
    addTrackItems(audio, m_mpv, QStringLiteral("audio"), QStringLiteral("aid"));
    QMenu* video = menu.addMenu(tr("Video"));
    addTrackItems(video, m_mpv, QStringLiteral("video"), QStringLiteral("vid"));
    menu.exec(globalPos - QPoint(0, menu.sizeHint().height()));
}

// ---- input ------------------------------------------------------------------
void MainWindow::keyPressEvent(QKeyEvent* e) {
    const Command cmd = m_hotkeys.commandForEvent(e);
    if (cmd != Command::None && m_dispatch->dispatch(cmd)) {
        e->accept();
        return;
    }
    QMainWindow::keyPressEvent(e);
}

void MainWindow::contextMenuEvent(QContextMenuEvent* e) {
    showContextMenu(e->globalPos());
}

void MainWindow::resizeEvent(QResizeEvent* e) {
    QMainWindow::resizeEvent(e);
    positionOverlays();
}

void MainWindow::positionOverlays() {
    m_idleScreen->setGeometry(m_mpv->rect());
    m_osd->setGeometry(m_mpv->rect());
    m_osd->raise();
    if (m_fullscreen) {
        const int h = m_bottom->height();
        m_bottom->setGeometry(0, m_mpv->height() - h, m_mpv->width(), h);
        m_bottom->raise();
    }
}

void MainWindow::revealControls() {
    m_mpv->unsetCursor();
    if (m_fullscreen && !m_bottom->isVisible()) {
        m_bottom->show();
        positionOverlays();
    }
    m_hideTimer->start(2500);
}

Qt::Edges MainWindow::resizeEdgesAt(const QPoint& globalPos) const {
    if (m_fullscreen || isMaximized())
        return {};
    const QRect r = frameGeometry();
    Qt::Edges e;
    if (globalPos.x() - r.left() < kResizeMargin) e |= Qt::LeftEdge;
    if (r.right() - globalPos.x() < kResizeMargin) e |= Qt::RightEdge;
    if (globalPos.y() - r.top() < kResizeMargin) e |= Qt::TopEdge;
    if (r.bottom() - globalPos.y() < kResizeMargin) e |= Qt::BottomEdge;
    return e;
}

static Qt::CursorShape cursorFor(Qt::Edges e) {
    if (e == (Qt::LeftEdge | Qt::TopEdge) || e == (Qt::RightEdge | Qt::BottomEdge))
        return Qt::SizeFDiagCursor;
    if (e == (Qt::RightEdge | Qt::TopEdge) || e == (Qt::LeftEdge | Qt::BottomEdge))
        return Qt::SizeBDiagCursor;
    if (e & (Qt::LeftEdge | Qt::RightEdge))
        return Qt::SizeHorCursor;
    return Qt::SizeVerCursor;
}

// Player shortcuts win over whatever control has keyboard focus in this window:
// a focused playlist or slider would otherwise keep Space, PgUp/PgDn, arrows…
// Exceptions: text entry, and the playlist keeps its own navigation keys.
bool MainWindow::handleShortcutFirst(QObject* obj, QKeyEvent* e) {
    auto* w = qobject_cast<QWidget*>(obj);
    if (!w || w == this || w != QApplication::focusWidget())
        return false;                      // window itself: keyPressEvent; propagation: once only
    if (w->window() != this)
        return false;                      // another window: dialogs, floating panels, menus
    if (qobject_cast<QLineEdit*>(w) || qobject_cast<QAbstractSpinBox*>(w)
        || qobject_cast<QTextEdit*>(w) || qobject_cast<QPlainTextEdit*>(w)
        || qobject_cast<QKeySequenceEdit*>(w) || (qobject_cast<QComboBox*>(w)
                                                  && static_cast<QComboBox*>(w)->isEditable()))
        return false;
    if (w == m_playlist->listView() && w->isVisible() && e->modifiers() == Qt::NoModifier) {
        switch (e->key()) {
        case Qt::Key_Up: case Qt::Key_Down: case Qt::Key_Home: case Qt::Key_End:
        case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Delete:
            return false;
        default:
            break;
        }
    }
    const Command cmd = m_hotkeys.commandForEvent(e);
    return cmd != Command::None && m_dispatch->dispatch(cmd);
}

bool MainWindow::eventFilter(QObject* obj, QEvent* event) {
    if (m_powerTimer && m_powerTimer->isActive()
        && (event->type() == QEvent::KeyPress || event->type() == QEvent::MouseButtonPress)) {
        cancelPowerCountdown(tr("Cancelled"));
        return true;
    }
    if (event->type() == QEvent::KeyPress && handleShortcutFirst(obj, static_cast<QKeyEvent*>(event)))
        return true;
    // Frameless edge resizing (any child of this window, mouse near the edge).
    if (event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonPress) {
        auto* w = qobject_cast<QWidget*>(obj);
        if (w && w->window() == this) {
            auto* me = static_cast<QMouseEvent*>(event);
            const Qt::Edges edges = resizeEdgesAt(me->globalPosition().toPoint());
            if (event->type() == QEvent::MouseButtonPress && edges &&
                me->button() == Qt::LeftButton && windowHandle()) {
                windowHandle()->startSystemResize(edges);
                return true;
            }
            if (event->type() == QEvent::MouseMove && !(me->buttons() & Qt::LeftButton)) {
                if (edges && !m_edgeCursor) {
                    QApplication::setOverrideCursor(cursorFor(edges));
                    m_edgeCursor = true;
                } else if (edges && m_edgeCursor) {
                    QApplication::changeOverrideCursor(cursorFor(edges));
                } else if (!edges && m_edgeCursor) {
                    QApplication::restoreOverrideCursor();
                    m_edgeCursor = false;
                }
            }
        }
    }

    if (obj == m_bottom && (event->type() == QEvent::Enter || event->type() == QEvent::MouseMove))
        revealControls();

    if (obj == m_mpv) {
        switch (event->type()) {
        case QEvent::Resize:
            positionOverlays();
            break;
        case QEvent::MouseMove: {
            revealControls();
            // PotPlayer: hold the left button on the video and move = move the window.
            auto* me = static_cast<QMouseEvent*>(event);
            if (m_dragWindow && m_pressButton == Qt::LeftButton && (me->buttons() & Qt::LeftButton)
                && !isFullScreen() && !isMaximized() && windowHandle()
                && (me->globalPosition().toPoint() - m_pressPos).manhattanLength()
                       > QApplication::startDragDistance()) {
                m_pressButton = Qt::NoButton;   // the release (if any) is no click
                windowHandle()->startSystemMove();
                return true;
            }
            break;
        }
        case QEvent::MouseButtonPress: {
            if (QWidget* f = QApplication::focusWidget(); f && f != this)
                f->clearFocus();            // clicking the video gives the keys back to the player
            auto* me = static_cast<QMouseEvent*>(event);
            m_pressPos = me->globalPosition().toPoint();
            m_pressButton = me->button();
            break;
        }
        case QEvent::MouseButtonRelease: {
            auto* me = static_cast<QMouseEvent*>(event);
            if (m_skipRelease) {
                m_skipRelease = false;
                return true;
            }
            if (me->button() != m_pressButton
                || (me->globalPosition().toPoint() - m_pressPos).manhattanLength()
                       > QApplication::startDragDistance())
                break;                      // a drag, not a click
            switch (me->button()) {
            case Qt::LeftButton: mouseClick(MouseSlot::LeftClick, MouseSlot::LeftDoubleClick); return true;
            case Qt::MiddleButton: mouseClick(MouseSlot::MiddleClick, MouseSlot::MiddleDoubleClick); return true;
            case Qt::BackButton: runMouseAction(MouseSlot::BackClick); return true;
            case Qt::ForwardButton: runMouseAction(MouseSlot::ForwardClick); return true;
            default: break;
            }
            break;
        }
        case QEvent::MouseButtonDblClick: {
            const Qt::MouseButton b = static_cast<QMouseEvent*>(event)->button();
            if (b == Qt::LeftButton || b == Qt::MiddleButton) {
                m_clickTimer->stop();       // it was a double-click: no single-click action
                m_skipRelease = true;
                runMouseAction(b == Qt::LeftButton ? MouseSlot::LeftDoubleClick : MouseSlot::MiddleDoubleClick);
                return true;
            }
            break;
        }
        case QEvent::Wheel: {
            // One action per wheel notch (120); touchpads add up small steps.
            const QPoint d = static_cast<QWheelEvent*>(event)->angleDelta();
            m_wheelAccY += d.y();
            m_wheelAccX += d.x();
            for (; m_wheelAccY >= 120; m_wheelAccY -= 120) runMouseAction(MouseSlot::WheelUp);
            for (; m_wheelAccY <= -120; m_wheelAccY += 120) runMouseAction(MouseSlot::WheelDown);
            for (; m_wheelAccX >= 120; m_wheelAccX -= 120) runMouseAction(MouseSlot::WheelLeft);
            for (; m_wheelAccX <= -120; m_wheelAccX += 120) runMouseAction(MouseSlot::WheelRight);
            return true;
        }
        case QEvent::ContextMenu:
            runMouseAction(MouseSlot::RightClick);
            return true;
        default:
            break;
        }
    }
    return QMainWindow::eventFilter(obj, event);
}

void MainWindow::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls() || e->mimeData()->hasText())
        e->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent* e) {
    QStringList items;
    if (e->mimeData()->hasUrls()) {
        for (const QUrl& u : e->mimeData()->urls())
            items << (u.isLocalFile() ? u.toLocalFile() : u.toString());
    } else if (e->mimeData()->hasText()) {   // e.g. a link dragged from a browser
        for (const QString& line : e->mimeData()->text().split(QLatin1Char('\n'), Qt::SkipEmptyParts))
            if (!line.trimmed().isEmpty())
                items << line.trimmed();
    }
    if (items.isEmpty())
        return;
    // A dropped subtitle attaches to the current video instead of replacing it.
    static const QStringList subExt = {"srt", "ass", "ssa", "vtt", "sub", "smi", "sup"};
    if (items.size() == 1 && subExt.contains(QFileInfo(items.first()).suffix().toLower())
        && !m_player->currentPath().isEmpty()) {
        m_player->loadSubtitle(items.first());
    } else {
        openUserContent(items);
    }
    e->acceptProposedAction();
}

} // namespace kp
