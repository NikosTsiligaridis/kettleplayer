// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/CommandId.h"
#include "app/FolderScan.h"

#include <QObject>
#include <QStringList>
#include <QVariant>

namespace kp {

class MpvWidget;

// Playback-domain logic sitting above MpvWidget: opening media, transport,
// seeking with configurable step sizes, speed, volume, stream cycling, and the
// state the UI/OSD reads. Window & fullscreen commands live in MainWindow.
class PlayerController : public QObject {
    Q_OBJECT
public:
    enum class OpenMode { Replace, Append, InsertNext };
    enum class RepeatMode { Off = 0, Playlist = 1, One = 2 };

    explicit PlayerController(MpvWidget* mpv, QObject* parent = nullptr);

    MpvWidget* mpvWidget() const { return m_mpv; }

    // Open media (files/URLs/"-"). Replace clears the playlist first.
    void open(const QStringList& items, OpenMode mode = OpenMode::Replace);
    // Open a file together with its folder siblings (PotPlayer "When files
    // opened"): the opened file plays, the rest are queued around it in order.
    void openWithSiblings(const Siblings& s);
    void loadSubtitle(const QString& path);
    // Adds an external subtitle the first time, reloads it afterwards (a file
    // that keeps growing, e.g. Whisper output). Keeps the user's on/off choice.
    void addOrReloadSubtitle(const QString& path, const QString& title, const QString& lang);
    // ffmpeg stream index of the selected audio track; -1 if none / unknown.
    int selectedAudioStream() const;
    bool hasAudio() const;

    // Repeat / shuffle.
    void setRepeatMode(RepeatMode m, bool announce = true);
    RepeatMode repeatMode() const { return m_repeat; }
    void cycleRepeat();
    void setShuffle(bool on, bool announce = true);
    bool shuffle() const { return m_shuffle; }
    void loadExternalAudio(const QString& path);

    // Transport / seeking (PLB-*).
    // Play/pause; after Stop or the end of the playlist it starts the last
    // entry again, and at the very end of a file it plays it from the start.
    void playPause();
    void play();                     // like playPause, but never pauses
    void playIndex(int index);       // (re)start a playlist entry, even the current one
    void stop(bool announce = true); // keeps the playlist, like PotPlayer
    void next();
    void prev();
    void seekRelative(double seconds);
    void frameStep(bool forward);
    void setSpeed(double speed);
    void nudgeSpeed(double factor);   // multiply current speed
    void resetSpeed();

    // Audio level.
    void changeVolume(int delta);
    void setVolume(int volume);
    void toggleMute();

    // Streams.
    void cycleVideo();
    void cycleAudio();
    void cycleSubtitle();
    void toggleSubtitles();

    // Subtitle sync & style.
    void adjustSubDelay(double deltaSeconds);
    void resetSubDelay();
    void subScaleStep(bool larger);
    void toggleSubBold();
    void subPosStep(int direction);   // -1 up, +1 down
    void resetSubPos();

    // Audio sync.
    void adjustAudioDelay(double deltaSeconds);
    void resetAudioDelay();

    // Color controls and capture.
    void adjustColor(const QString& prop, int delta);
    void resetColor();
    void screenshot(bool windowed);

    // A-B repeat and chapters.
    void abSetA();
    void abSetB();
    void abClear();
    void prevChapter();
    void nextChapter();

    // Video frame: zoom, stretch, pan, rotate, flip, deinterlace.
    void zoomStep(double deltaLog2);           // ±0.1 per step
    void stretchStep(bool horizontal, double delta);
    void panStep(double dx, double dy);
    void resetFrame();                         // zoom/scale/pan back to default
    void cycleRotation();
    void toggleFlip(bool horizontal);
    void cycleDeinterlace();

    // Hardware ↔ software decoding, live, for this session (the H/W·S/W
    // badge). `hwMode` is the mode to use for hardware ("auto-safe" if "no").
    void toggleHwdec(const QString& hwMode);
    // Decoding in hardware now; with no video, whether hardware is requested.
    bool hardwareDecoding() const;

    // Audio output device. Name from mpv's audio-device-list.
    void setAudioDevice(const QString& name, const QString& description);

    // Aspect ratio cycle.
    void cycleAspect();

    // Session memory: current file + force a resume checkpoint emit.
    QString currentPath() const { return m_curPath; }
    void saveCheckpointNow();

    // Seek-step configuration (seconds). Defaults mirror PotPlayer.
    void setSeekSteps(double small, double medium, double large);
    double seekStepSmall() const { return m_seekSmall; }
    void setKeyframeSeek(bool on) { m_keyframeSeek = on; }   // step jumps snap to keyframes
    bool keyframeSeek() const { return m_keyframeSeek; }
    double seekStepMedium() const { return m_seekMedium; }
    double seekStepLarge() const { return m_seekLarge; }

    // State accessors for the OSD / info overlay.
    bool paused() const;
    double timePos() const;
    double duration() const;
    int volume() const;
    bool muted() const;
    double speed() const;
    QString mediaTitle() const;
    QString hwdecCurrent() const;

signals:
    void osd(const QString& text, int milliseconds = 1200);
    void playStateChanged(bool paused);
    void positionChanged(double timePos, double duration);
    // Emitted when a file's resume point should be persisted (path changed, or
    // on explicit save). seconds<0 / empty path means nothing to store.
    void positionCheckpoint(const QString& path, double seconds, double duration);
    void repeatModeChanged(RepeatMode mode);
    void shuffleChanged(bool on);

private slots:
    void onPropertyChanged(const QString& name, const QVariant& value);
    void onFileLoaded();

private:
    MpvWidget* m_mpv;
    double m_seekSmall = 5.0;
    bool m_keyframeSeek = false;
    double m_seekMedium = 60.0;
    double m_seekLarge = 600.0;
    int m_aspectIndex = 0;
    RepeatMode m_repeat = RepeatMode::Off;
    bool m_shuffle = false;
    bool stepFromIdle(int dir);
    void reportHwdec();
    bool m_hwdecPending = false;   // waiting to tell whether hardware took over
    void setCurrentPath(const QString& newPath);
    int m_lastIndex = 0;   // playlist entry that played last (for Play after Stop)

    // Session-memory tracking.
    QString m_curPath;
    double m_lastPos = -1.0;
    double m_lastDur = 0.0;
};

} // namespace kp
