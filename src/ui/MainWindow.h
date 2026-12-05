// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include "app/MouseActions.h"
#include "app/CommandId.h"
#include "app/CommandLine.h"
#include "app/ConfigStore.h"
#include "input/Hotkeys.h"
#include "app/EndAction.h"

#include <QMainWindow>
#include <QPointer>
#include <QString>

class QTimer;          // Qt global classes (not in namespace kp)
class QVBoxLayout;
class QSystemTrayIcon;
class QDialog;

namespace kp {

class MpvWidget;
class PlayerController;
class CommandDispatcher;
class Osd;
class IdleScreen;
class TitleBar;
class BottomPanel;
class PlaylistPanel;
class ControlPanel;
class ScreenSaverInhibitor;
class Thumbnailer;
class WhisperService;
struct WhisperModel;
class ModelDownloader;
class ThumbnailPopup;

// Frameless, PotPlayer-style main window:
//   ┌ TitleBar ([KettlePlayer ˅] [MP4] title …  pin – □ ⛶ ✕) ──────────┐
//   │ video (MpvWidget)                                │ playlist dock │
//   │ BottomPanel (seek row + transport row)           │               │
//   └──────────────────────────────────────────────────┴───────────────┘
// In fullscreen the title bar hides and the bottom panel floats over the video,
// auto-hiding with the cursor (as PotPlayer does).
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    void applyCli(const CliOptions& opts);
    void handleRemoteOpen(const QStringList& args);

    // Run a command by its keymap token (e.g. "toggle-fullscreen"); used by
    // the KP_RUN_COMMANDS QA hook. Returns false for unknown tokens.
    bool runCommandToken(const QString& token);

    MpvWidget* mpv() const { return m_mpv; }
    PlayerController* player() const { return m_player; }

protected:
    void keyPressEvent(QKeyEvent*) override;
    void contextMenuEvent(QContextMenuEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void changeEvent(QEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;
    void closeEvent(QCloseEvent*) override;
    bool eventFilter(QObject* obj, QEvent* event) override;
    bool handleShortcutFirst(QObject* obj, QKeyEvent* e);

private:
    void registerCommands();
    // `intro` (the first-run sound) is queued right before the opened file.
    void openUserContent(const QStringList& items, const QString& intro = QString());
    // Video/audio to queue for `items` (folders and playlists expanded);
    // tells the user what was skipped. Empty: nothing playable.
    QStringList playableItems(const QStringList& items);
    QString prepareIntro();   // copies the bundled intro to the data folder
    void openFilesDialog();
    void openFolderDialog();
    void openUrlDialog();
    void loadSubtitleDialog();
    void downloadSubtitlesDialog();
    void toggleWhisper();
    void startWhisper();
    void downloadWhisperModels(QList<WhisperModel> models);
    void reopenLast();
    void toggleFullscreen(bool stretch);
    void exitFullscreen();
    void applyFullscreenChrome(bool fullscreen);
    void toggleMaximize();
    void setWindowScale(double factor);
    void setWindowMaximized();
    void showPlaybackInfo();
    void showShortInfo();
    void trashFiles();
    void jumpToTimeDialog();
    void openPreferences(int tab = 0);
    void applyPreset(const QString& name);
    void savePresetDialog();
    void applySettings();
    void reloadHotkeys();
    void runMouseAction(MouseSlot slot);
    void mouseClick(MouseSlot single, MouseSlot dbl);   // waits for a possible double-click
    void positionOverlays();
    void revealControls();
    void showContextMenu(const QPoint& globalPos);
    void showSubtitleMenu(const QPoint& globalPos);
    void showStreamMenu(const QPoint& globalPos);
    void togglePlaylist();
    void toggleControlPanel();
    void updateTitle();
    void refreshThumbnailSource();
    void setEndAction(EndAction a, bool announce = true);
    void checkPlaylistEnd();
    void performEndAction();
    void startPowerCountdown();
    void cancelPowerCountdown(const QString& why);
    void firePowerAction();
    void updateTray();
    void toggleShown();
    Qt::Edges resizeEdgesAt(const QPoint& globalPos) const;
    QSize videoSize() const;

    MpvWidget* m_mpv = nullptr;
    PlayerController* m_player = nullptr;
    CommandDispatcher* m_dispatch = nullptr;
    Osd* m_osd = nullptr;
    IdleScreen* m_idleScreen = nullptr;
    // The logo shows while nothing is loaded and while an audio-only file plays.
    bool m_mpvIdle = true;
    bool m_audioOnly = false;
    bool m_switchingFile = false;   // between end-file and file-loaded
    void updateIdleScreen();
    bool currentHasNoVideo() const;
    TitleBar* m_titleBar = nullptr;
    BottomPanel* m_bottom = nullptr;
    QWidget* m_body = nullptr;
    QVBoxLayout* m_bodyLayout = nullptr;
    PlaylistPanel* m_playlist = nullptr;
    ControlPanel* m_controlPanel = nullptr;
    ScreenSaverInhibitor* m_inhibitor = nullptr;
    Thumbnailer* m_thumbs = nullptr;
    WhisperService* m_whisper = nullptr;
    ModelDownloader* m_modelDl = nullptr;
    ThumbnailPopup* m_thumbPopup = nullptr;
    bool m_thumbsActive = false;
    EndAction m_endAction = EndAction::Nothing;   // session-only by design
    bool m_endHandled = false;
    QTimer* m_powerTimer = nullptr;
    int m_powerLeft = 0;
    QSystemTrayIcon* m_tray = nullptr;
    QPointer<QDialog> m_subDownload;
    QTimer* m_hideTimer = nullptr;
    Hotkeys m_hotkeys;
    ConfigStore m_config;

    bool m_fullscreen = false;
    bool m_paused = true;
    bool m_edgeCursor = false;
    // Mouse actions on the video (Preferences → Mouse).
    QHash<int, QString> m_mouseActions;     // MouseSlot → command token
    QTimer* m_clickTimer = nullptr;         // single click waits out the double-click time
    MouseSlot m_pendingClick = MouseSlot::LeftClick;
    QPoint m_pressPos;
    Qt::MouseButton m_pressButton = Qt::NoButton;
    bool m_skipRelease = false;             // release that ends a double-click
    int m_wheelAccX = 0, m_wheelAccY = 0;   // touchpads send small steps
    bool m_dragWindow = true;               // hold-and-drag on the video moves the window
    int m_mouseSeek = 5;                    // seconds per mouse seek action
    QString m_titleOverride;
    QStringList m_lastContent;
    QString m_introPath;   // set once the intro was queued this session
};

} // namespace kp
