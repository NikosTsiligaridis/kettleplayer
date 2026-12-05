// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/MouseActions.h"
#include <QString>
#include <QByteArray>
#include <QHash>
#include <QStringList>

namespace kp {

// Persistent settings + per-file session memory. Backed by
// QSettings (INI under $XDG_CONFIG_HOME/KettlePlayer). Resume positions are
// keyed by file path; the list is capped to keep the file small.
class ConfigStore {
public:
    ConfigStore();

    // General
    int volume() const;
    void setVolume(int v);
    bool muted() const;
    void setMuted(bool m);

    int folderMode() const;           // FolderMode, default Similar (1)
    void setFolderMode(int m);
    int repeatMode() const;           // PlayerController::RepeatMode, default Off
    void setRepeatMode(int m);
    bool shuffle() const;
    void setShuffle(bool on);

    bool trayIcon() const;            // tray icon + minimize to tray (default off)
    void setTrayIcon(bool on);

    bool seekThumbnails() const;      // seek-bar previews (default on)
    void setSeekThumbnails(bool on);

    bool dragWindowByVideo() const;   // hold-and-drag on the video moves the window (default on)
    void setDragWindowByVideo(bool on);

    bool preventScreensaver() const;  // keep the screen awake while playing (default on)
    void setPreventScreensaver(bool on);

    bool rememberPositions() const;   // resume where a file was left (default on)
    void setRememberPositions(bool on);

    // Audio output device (mpv name; "auto" = system default)
    QString audioDevice() const;
    void setAudioDevice(const QString& name);

    // Decode / render
    QString hwdecMode() const;        // default "auto-safe"
    void setHwdecMode(const QString& m);

    // Subtitles
    double defaultSubScale() const;   // default 1.0
    void setDefaultSubScale(double s);
    // Online subtitle download. Languages: ISO codes, e.g. {"en","el"};
    // default English plus the system language.
    QStringList subtitleLanguages() const;
    void setSubtitleLanguages(const QStringList& langs);
    // The user's own OpenSubtitles.com API key (stored in the config file,
    // which is private to the user; never logged).
    QString openSubtitlesApiKey() const;
    void setOpenSubtitlesApiKey(const QString& key);
    // Whisper speech-to-subtitles: model id (see WhisperModels) and
    // spoken language code ("" = auto-detect).
    QString whisperModel() const;     // default "small"
    void setWhisperModel(const QString& id);
    QString whisperLanguage() const;  // default ""
    void setWhisperLanguage(const QString& code);

    // Capture
    QString screenshotDir() const;    // default ~/Pictures
    void setScreenshotDir(const QString& d);

    // Seek steps (seconds): small/medium/large
    int seekSmall() const;
    int seekMedium() const;
    int seekLarge() const;
    void setSeekSteps(int small, int medium, int large);
    int seekMouse() const;              // mouse seek actions (wheel, buttons)
    bool seekKeyframes() const;         // step jumps snap to keyframes (fast, inexact); default off
    void setSeekKeyframes(bool on);
    bool introPlayed() const;           // first-run intro sound already queued once
    void setIntroPlayed(bool on);
    void setSeekMouse(int seconds);

    // Recent files: newest first, de-duplicated, capped.
    QStringList recentFiles() const;

    // Mouse actions on the video: command token per slot, "" = nothing.
    QString mouseAction(MouseSlot slot) const;
    void setMouseAction(MouseSlot slot, const QString& token);
    void resetMouseActions();
    void addRecent(const QString& pathOrUrl);
    void clearRecent();
    static constexpr int kMaxRecent = 15;

    // Window geometry
    QByteArray windowGeometry() const;
    void setWindowGeometry(const QByteArray& g);

    // Hotkey overrides: command-token → key chord (portable text).
    QHash<QString, QString> userBindings() const;
    void setUserBinding(const QString& token, const QString& keyChord);
    void clearUserBindings();

    // Presets: named snapshots of the user's *settings* — not session
    // state (resume points, recent files, window geometry, volume/mute).
    // Stored as INI files under <config dir>/presets/<name>.ini.
    QStringList presetNames() const;
    bool savePreset(const QString& name);
    bool loadPreset(const QString& name);     // false if missing / invalid name
    bool deletePreset(const QString& name);
    static bool isValidPresetName(const QString& name);

    // Per-file resume (seconds). <0 means "none stored".
    double resumePosition(const QString& path) const;
    void saveResumePosition(const QString& path, double seconds, double duration);
    void clearResume(const QString& path);

private:
    static QString keyFor(const QString& path);
};

} // namespace kp
