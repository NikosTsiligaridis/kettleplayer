// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine/PlayerController.h"
#include "engine/MpvWidget.h"
#include "app/PlaylistOps.h"

#include <QFileInfo>
#include <QTimer>
#include <QUrl>
#include <cmath>

namespace kp {

namespace {
// Aspect presets cycled by Ctrl+F6 (value → mpv "video-aspect-override").
struct Aspect { const char* label; const char* value; };
const Aspect kAspects[] = {
    {"Default", "-1"},
    {"4:3", "1.3333"},
    {"16:9", "1.7777"},
    {"16:10", "1.6"},
    {"1.85:1", "1.85"},
    {"2.35:1", "2.35"},
};

} // namespace

PlayerController::PlayerController(MpvWidget* mpv, QObject* parent)
    : QObject(parent), m_mpv(mpv) {
    connect(m_mpv, &MpvWidget::propertyChanged,
            this, &PlayerController::onPropertyChanged);
    connect(m_mpv, &MpvWidget::fileLoaded,
            this, &PlayerController::onFileLoaded);
    m_mpv->observeProperty(QStringLiteral("path"));
}

void PlayerController::open(const QStringList& items, OpenMode mode) {
    if (items.isEmpty())
        return;
    if (mode == OpenMode::InsertNext) {
        const int pos = m_mpv->property(QStringLiteral("playlist-pos")).toInt();
        const int count = m_mpv->property(QStringLiteral("playlist-count")).toInt();
        for (const QStringList& c : insertNextCommands(items, pos, count))
            m_mpv->command(c);
        return;
    }
    bool first = (mode == OpenMode::Replace);
    for (const QString& item : items) {
        m_mpv->command({QStringLiteral("loadfile"), item,
                        first ? QStringLiteral("replace") : QStringLiteral("append-play")});
        first = false;
    }
}

void PlayerController::openWithSiblings(const Siblings& s) {
    for (const QStringList& c : siblingLoadCommands(s.files, s.index))
        m_mpv->command(c);
    if (m_shuffle && s.files.size() > 1)
        m_mpv->command({QStringLiteral("playlist-shuffle")});
}

void PlayerController::setRepeatMode(RepeatMode m, bool announce) {
    m_repeat = m;
    m_mpv->setProperty(QStringLiteral("loop-file"),
                       m == RepeatMode::One ? QStringLiteral("inf") : QStringLiteral("no"));
    m_mpv->setProperty(QStringLiteral("loop-playlist"),
                       m == RepeatMode::Playlist ? QStringLiteral("inf") : QStringLiteral("no"));
    if (announce)
        emit osd(m == RepeatMode::Off ? tr("Repeat: off")
                 : m == RepeatMode::Playlist ? tr("Repeat: playlist") : tr("Repeat: current item"));
    emit repeatModeChanged(m);
}

void PlayerController::cycleRepeat() {
    setRepeatMode(static_cast<RepeatMode>((static_cast<int>(m_repeat) + 1) % 3));
}

void PlayerController::setShuffle(bool on, bool announce) {
    if (on != m_shuffle)
        m_mpv->command({on ? QStringLiteral("playlist-shuffle")
                           : QStringLiteral("playlist-unshuffle")});
    m_shuffle = on;
    if (announce)
        emit osd(on ? tr("Shuffle: on") : tr("Shuffle: off"));
    emit shuffleChanged(on);
}

void PlayerController::loadSubtitle(const QString& path) {
    m_mpv->command({QStringLiteral("sub-add"), path, QStringLiteral("select")});
    emit osd(tr("Subtitle loaded"));
}

void PlayerController::addOrReloadSubtitle(const QString& path, const QString& title,
                                           const QString& lang) {
    const QVariantList tracks = m_mpv->property(QStringLiteral("track-list")).toList();
    for (const QVariant& tv : tracks) {
        const QVariantMap t = tv.toMap();
        if (t.value(QStringLiteral("type")).toString() == QLatin1String("sub")
            && t.value(QStringLiteral("external-filename")).toString() == path) {
            m_mpv->command({QStringLiteral("sub-reload"), t.value(QStringLiteral("id")).toString()});
            return;
        }
    }
    m_mpv->command({QStringLiteral("sub-add"), path, QStringLiteral("select"), title, lang});
}

int PlayerController::selectedAudioStream() const {
    const QVariantList tracks = m_mpv->property(QStringLiteral("track-list")).toList();
    for (const QVariant& tv : tracks) {
        const QVariantMap t = tv.toMap();
        if (t.value(QStringLiteral("type")).toString() == QLatin1String("audio")
            && t.value(QStringLiteral("selected")).toBool() && !t.value(QStringLiteral("external")).toBool())
            return t.value(QStringLiteral("ff-index"), -1).toInt();
    }
    return -1;
}

bool PlayerController::hasAudio() const {
    const QVariantList tracks = m_mpv->property(QStringLiteral("track-list")).toList();
    for (const QVariant& tv : tracks)
        if (tv.toMap().value(QStringLiteral("type")).toString() == QLatin1String("audio"))
            return true;
    return false;
}

void PlayerController::loadExternalAudio(const QString& path) {
    m_mpv->command({QStringLiteral("audio-add"), path, QStringLiteral("select")});
    emit osd(tr("Audio track loaded"));
}

void PlayerController::playPause() {
    if (m_mpv->propertyBool(QStringLiteral("idle-active"), true)
        || m_mpv->propertyBool(QStringLiteral("eof-reached"))) {
        play();
        return;
    }
    m_mpv->command({QStringLiteral("cycle"), QStringLiteral("pause")});
}

void PlayerController::play() {
    if (m_mpv->propertyBool(QStringLiteral("idle-active"), true)) {
        const int count = static_cast<int>(m_mpv->propertyDouble(QStringLiteral("playlist-count")));
        if (count > 0)
            playIndex(qBound(0, m_lastIndex, count - 1));
        return;
    }
    if (m_mpv->propertyBool(QStringLiteral("eof-reached")))
        m_mpv->command({QStringLiteral("seek"), QStringLiteral("0"), QStringLiteral("absolute")});
    m_mpv->setProperty(QStringLiteral("pause"), false);
}

void PlayerController::playIndex(int index) {
    m_mpv->setProperty(QStringLiteral("pause"), false);
    m_mpv->command({QStringLiteral("playlist-play-index"), QString::number(index)});
}

void PlayerController::stop(bool announce) {
    m_mpv->command({QStringLiteral("stop"), QStringLiteral("keep-playlist")});
    if (announce)
        emit osd(tr("Stopped"));
}

void PlayerController::next() {
    if (!stepFromIdle(+1))
        m_mpv->command({QStringLiteral("playlist-next"), QStringLiteral("weak")});
}

void PlayerController::prev() {
    if (!stepFromIdle(-1))
        m_mpv->command({QStringLiteral("playlist-prev"), QStringLiteral("weak")});
}

// After Stop or the end of the playlist nothing is current, so mpv's
// playlist-next/prev have nothing to step from: step from the last played entry.
bool PlayerController::stepFromIdle(int dir) {
    if (!m_mpv->propertyBool(QStringLiteral("idle-active")))
        return false;
    const int count = static_cast<int>(m_mpv->propertyDouble(QStringLiteral("playlist-count")));
    const int target = m_lastIndex + dir;
    if (target >= 0 && target < count)
        playIndex(target);
    return true;
}

void PlayerController::seekRelative(double seconds) {
    // Exact by default: land where asked. Snapping to keyframes (PotPlayer's
    // "Jump to keyframe", opt-in) is faster but can be many seconds off.
    m_mpv->command({QStringLiteral("seek"), QString::number(seconds),
                    m_keyframeSeek ? QStringLiteral("relative+keyframes")
                                   : QStringLiteral("relative+exact")});
    const QString dir = seconds >= 0 ? QStringLiteral("»") : QStringLiteral("«");
    emit osd(QStringLiteral("%1 %2s").arg(dir).arg(std::abs(seconds)));
}

void PlayerController::frameStep(bool forward) {
    m_mpv->command({forward ? QStringLiteral("frame-step")
                            : QStringLiteral("frame-back-step")});
}

void PlayerController::setSpeed(double speed) {
    m_mpv->setProperty(QStringLiteral("speed"), speed);
    emit osd(QStringLiteral("%1×").arg(speed, 0, 'g', 3));
}

void PlayerController::nudgeSpeed(double factor) {
    const double cur = m_mpv->propertyDouble(QStringLiteral("speed"), 1.0);
    double next = cur * factor;
    next = std::clamp(next, 0.1, 100.0);
    setSpeed(next);
}

void PlayerController::resetSpeed() {
    setSpeed(1.0);
}

void PlayerController::changeVolume(int delta) {
    int vol = static_cast<int>(m_mpv->propertyDouble(QStringLiteral("volume"), 100.0));
    vol = std::clamp(vol + delta, 0, 130);
    setVolume(vol);
}

void PlayerController::setVolume(int volume) {
    volume = std::clamp(volume, 0, 130);
    m_mpv->setProperty(QStringLiteral("volume"), static_cast<double>(volume));
    emit osd(tr("Volume %1%").arg(volume));
}

void PlayerController::toggleMute() {
    m_mpv->command({QStringLiteral("cycle"), QStringLiteral("mute")});
    const bool m = !m_mpv->propertyBool(QStringLiteral("mute"), false);
    emit osd(m ? tr("Muted") : tr("Unmuted"));
}

void PlayerController::cycleVideo() {
    m_mpv->command({QStringLiteral("cycle"), QStringLiteral("vid")});
}

void PlayerController::cycleAudio() {
    m_mpv->command({QStringLiteral("cycle"), QStringLiteral("aid")});
}

void PlayerController::cycleSubtitle() {
    m_mpv->command({QStringLiteral("cycle"), QStringLiteral("sid")});
}

void PlayerController::toggleSubtitles() {
    m_mpv->command({QStringLiteral("cycle"), QStringLiteral("sub-visibility")});
}

// ---- subtitle sync / style -------------------------------------------------
void PlayerController::adjustSubDelay(double deltaSeconds) {
    const double cur = m_mpv->propertyDouble(QStringLiteral("sub-delay"));
    const double next = cur + deltaSeconds;
    m_mpv->setProperty(QStringLiteral("sub-delay"), next);
    emit osd(tr("Subtitle sync: %1%2 s")
                 .arg(next >= 0 ? QStringLiteral("+") : QString())
                 .arg(next, 0, 'f', 2));
}

void PlayerController::resetSubDelay() {
    m_mpv->setProperty(QStringLiteral("sub-delay"), 0.0);
    emit osd(tr("Subtitle sync: 0.00 s"));
}

void PlayerController::subScaleStep(bool larger) {
    double s = m_mpv->propertyDouble(QStringLiteral("sub-scale"), 1.0);
    s = std::clamp(s + (larger ? 0.1 : -0.1), 0.2, 4.0);
    m_mpv->setProperty(QStringLiteral("sub-scale"), s);
    emit osd(tr("Subtitle size: %1%").arg(static_cast<int>(s * 100)));
}

void PlayerController::toggleSubBold() {
    m_mpv->command({QStringLiteral("cycle"), QStringLiteral("sub-bold")});
    emit osd(tr("Subtitle bold toggled"));
}

void PlayerController::subPosStep(int direction) {
    double p = m_mpv->propertyDouble(QStringLiteral("sub-pos"), 100.0);
    p = std::clamp(p + (direction < 0 ? -1.0 : 1.0), 0.0, 150.0);
    m_mpv->setProperty(QStringLiteral("sub-pos"), p);
    emit osd(tr("Subtitle position: %1").arg(static_cast<int>(p)));
}

void PlayerController::resetSubPos() {
    m_mpv->setProperty(QStringLiteral("sub-pos"), 100.0);
    emit osd(tr("Subtitle position reset"));
}

// ---- audio sync -------------------------------------------------------------
void PlayerController::adjustAudioDelay(double deltaSeconds) {
    const double cur = m_mpv->propertyDouble(QStringLiteral("audio-delay"));
    const double next = cur + deltaSeconds;
    m_mpv->setProperty(QStringLiteral("audio-delay"), next);
    emit osd(tr("Audio sync: %1%2 s")
                 .arg(next >= 0 ? QStringLiteral("+") : QString())
                 .arg(next, 0, 'f', 2));
}

void PlayerController::resetAudioDelay() {
    m_mpv->setProperty(QStringLiteral("audio-delay"), 0.0);
    emit osd(tr("Audio sync: 0.00 s"));
}

void PlayerController::saveCheckpointNow() {
    emit positionCheckpoint(m_curPath, m_lastPos, m_lastDur);
}

// ---- color controls ---------------------------------------------------------
void PlayerController::adjustColor(const QString& prop, int delta) {
    int v = static_cast<int>(m_mpv->propertyDouble(prop, 0.0));
    v = std::clamp(v + delta, -100, 100);
    m_mpv->setProperty(prop, v);
    QString label = prop;
    label[0] = label[0].toUpper();
    emit osd(QStringLiteral("%1: %2").arg(label).arg(v));
}

void PlayerController::resetColor() {
    for (const char* p : {"brightness", "contrast", "saturation", "hue", "gamma"})
        m_mpv->setProperty(QString::fromLatin1(p), 0);
    emit osd(tr("Color reset"));
}

// ---- capture ----------------------------------------------------------------
void PlayerController::screenshot(bool windowed) {
    // "video" = decoded frame + subs; "window" = exactly what's on screen.
    m_mpv->command({QStringLiteral("screenshot"),
                    windowed ? QStringLiteral("window") : QStringLiteral("video")});
    emit osd(tr("Screenshot saved"));
}

// ---- A-B repeat -------------------------------------------------------------
static QString mmss(double seconds) {
    if (seconds < 0) seconds = 0;
    const int t = static_cast<int>(seconds);
    return QStringLiteral("%1:%2").arg(t / 60).arg(t % 60, 2, 10, QLatin1Char('0'));
}

void PlayerController::abSetA() {
    const double pos = timePos();
    m_mpv->setProperty(QStringLiteral("ab-loop-a"), pos);
    emit osd(tr("A-B: point A = %1").arg(mmss(pos)));
}

void PlayerController::abSetB() {
    const double pos = timePos();
    m_mpv->setProperty(QStringLiteral("ab-loop-b"), pos);
    emit osd(tr("A-B: point B = %1 (looping)").arg(mmss(pos)));
}

void PlayerController::abClear() {
    m_mpv->setProperty(QStringLiteral("ab-loop-a"), QStringLiteral("no"));
    m_mpv->setProperty(QStringLiteral("ab-loop-b"), QStringLiteral("no"));
    emit osd(tr("A-B repeat cleared"));
}

void PlayerController::prevChapter() {
    m_mpv->command({QStringLiteral("add"), QStringLiteral("chapter"),
                    QStringLiteral("-1")});
}

void PlayerController::nextChapter() {
    m_mpv->command({QStringLiteral("add"), QStringLiteral("chapter"),
                    QStringLiteral("1")});
}

void PlayerController::cycleAspect() {
    const int n = static_cast<int>(std::size(kAspects));
    m_aspectIndex = (m_aspectIndex + 1) % n;
    const Aspect& a = kAspects[m_aspectIndex];
    m_mpv->setProperty(QStringLiteral("video-aspect-override"),
                       QString::fromLatin1(a.value));
    emit osd(tr("Aspect: %1").arg(QString::fromLatin1(a.label)));
}

// ---- video frame ------------------------------------------------------------
void PlayerController::zoomStep(double deltaLog2) {
    const double z = std::clamp(m_mpv->propertyDouble(QStringLiteral("video-zoom")) + deltaLog2, -2.0, 3.0);
    m_mpv->setProperty(QStringLiteral("video-zoom"), z);
    emit osd(tr("Zoom: %1%").arg(qRound(std::pow(2.0, z) * 100)));
}

void PlayerController::stretchStep(bool horizontal, double delta) {
    const QString prop = horizontal ? QStringLiteral("video-scale-x") : QStringLiteral("video-scale-y");
    const double v = std::clamp(m_mpv->propertyDouble(prop, 1.0) + delta, 0.2, 4.0);
    m_mpv->setProperty(prop, v);
    emit osd((horizontal ? tr("Horizontal scale: %1%") : tr("Vertical scale: %1%")).arg(qRound(v * 100)));
}

void PlayerController::panStep(double dx, double dy) {
    if (dx != 0.0)
        m_mpv->setProperty(QStringLiteral("video-pan-x"),
            std::clamp(m_mpv->propertyDouble(QStringLiteral("video-pan-x")) + dx, -3.0, 3.0));
    if (dy != 0.0)
        m_mpv->setProperty(QStringLiteral("video-pan-y"),
            std::clamp(m_mpv->propertyDouble(QStringLiteral("video-pan-y")) + dy, -3.0, 3.0));
    emit osd(tr("Move video"));
}

void PlayerController::resetFrame() {
    for (const char* p : {"video-zoom", "video-pan-x", "video-pan-y"})
        m_mpv->setProperty(QString::fromLatin1(p), 0.0);
    m_mpv->setProperty(QStringLiteral("video-scale-x"), 1.0);
    m_mpv->setProperty(QStringLiteral("video-scale-y"), 1.0);
    emit osd(tr("Frame: original size and position"));
}

void PlayerController::cycleRotation() {
    const int r = (static_cast<int>(m_mpv->propertyDouble(QStringLiteral("video-rotate"))) + 90) % 360;
    m_mpv->setProperty(QStringLiteral("video-rotate"), r);
    emit osd(r == 0 ? tr("Rotation: off") : tr("Rotation: %1°").arg(r));
}

void PlayerController::toggleFlip(bool horizontal) {
    m_mpv->command({QStringLiteral("vf"), QStringLiteral("toggle"),
                    horizontal ? QStringLiteral("hflip") : QStringLiteral("vflip")});
    emit osd(horizontal ? tr("Flip horizontal") : tr("Flip vertical"));
}

void PlayerController::cycleDeinterlace() {
    // mpv: deinterlace = no | yes | auto (auto = only interlaced-flagged frames)
    const QString cur = m_mpv->property(QStringLiteral("deinterlace")).toString();
    const QString next = cur == QLatin1String("auto") ? QStringLiteral("yes")
                       : cur == QLatin1String("yes") ? QStringLiteral("no") : QStringLiteral("auto");
    m_mpv->setProperty(QStringLiteral("deinterlace"), next);
    emit osd(next == QLatin1String("auto") ? tr("Deinterlace: auto")
             : next == QLatin1String("yes") ? tr("Deinterlace: on") : tr("Deinterlace: off"));
}

bool PlayerController::hardwareDecoding() const {
    const QString cur = hwdecCurrent();   // empty while no video is decoded
    if (!cur.isEmpty())
        return cur != QLatin1String("no");
    return m_mpv->property(QStringLiteral("hwdec")).toString() != QLatin1String("no");
}

void PlayerController::toggleHwdec(const QString& hwMode) {
    const bool video = !hwdecCurrent().isEmpty();
    if (hardwareDecoding()) {
        m_hwdecPending = false;
        m_mpv->setProperty(QStringLiteral("hwdec"), QStringLiteral("no"));
        emit osd(tr("Software decoding"));
        return;
    }
    const QString mode = hwMode.isEmpty() || hwMode == QLatin1String("no")
                             ? QStringLiteral("auto-safe") : hwMode;
    m_mpv->setProperty(QStringLiteral("hwdec"), mode);   // mpv swaps the decoder in place
    if (!video) {
        emit osd(tr("Hardware decoding on"));
        return;
    }
    // Success shows up as a hwdec-current change; no change means no
    // hardware decoder took the video.
    m_hwdecPending = true;
    QTimer::singleShot(1500, this, [this] {
        if (m_hwdecPending)
            reportHwdec();
    });
}

void PlayerController::reportHwdec() {
    m_hwdecPending = false;
    const QString cur = hwdecCurrent();
    if (cur.isEmpty() || cur == QLatin1String("no"))
        emit osd(tr("Hardware decoding unavailable for this video, using software"), 3000);
    else
        emit osd(tr("Hardware decoding: %1").arg(cur));
}

void PlayerController::setAudioDevice(const QString& name, const QString& description) {
    m_mpv->setProperty(QStringLiteral("audio-device"), name);
    emit osd(tr("Audio output: %1").arg(description.isEmpty() ? name : description));
}

void PlayerController::setSeekSteps(double small, double medium, double large) {
    m_seekSmall = small;
    m_seekMedium = medium;
    m_seekLarge = large;
}

// ---- state ------------------------------------------------------------------
bool PlayerController::paused() const { return m_mpv->propertyBool(QStringLiteral("pause"), true); }
double PlayerController::timePos() const { return m_mpv->propertyDouble(QStringLiteral("time-pos")); }
double PlayerController::duration() const { return m_mpv->propertyDouble(QStringLiteral("duration")); }
int PlayerController::volume() const { return static_cast<int>(m_mpv->propertyDouble(QStringLiteral("volume"), 100.0)); }
bool PlayerController::muted() const { return m_mpv->propertyBool(QStringLiteral("mute"), false); }
double PlayerController::speed() const { return m_mpv->propertyDouble(QStringLiteral("speed"), 1.0); }
QString PlayerController::mediaTitle() const { return m_mpv->property(QStringLiteral("media-title")).toString(); }
QString PlayerController::hwdecCurrent() const { return m_mpv->property(QStringLiteral("hwdec-current")).toString(); }

void PlayerController::onPropertyChanged(const QString& name, const QVariant& value) {
    if (name == QLatin1String("hwdec-current")) {
        const QString hw = value.toString();
        if (m_hwdecPending && !hw.isEmpty() && hw != QLatin1String("no"))
            reportHwdec();
    } else if (name == QLatin1String("pause")) {
        emit playStateChanged(value.toBool());
    } else if (name == QLatin1String("time-pos")) {
        const double pos = value.toDouble();
        m_lastPos = pos;
        emit positionChanged(pos, m_lastDur);
    } else if (name == QLatin1String("duration")) {
        m_lastDur = value.toDouble();
    } else if (name == QLatin1String("path")) {
        setCurrentPath(value.toString());
    }
}

void PlayerController::setCurrentPath(const QString& newPath) {
    if (newPath == m_curPath)
        return;
    // File switched: persist the outgoing file's resume point first.
    if (!m_curPath.isEmpty())
        emit positionCheckpoint(m_curPath, m_lastPos, m_lastDur);
    m_curPath = newPath;
    m_lastPos = -1.0;
}

void PlayerController::onFileLoaded() {
    // The "path" notification can arrive after file-loaded; read it now so
    // everything reacting to file-loaded sees the new file.
    setCurrentPath(m_mpv->property(QStringLiteral("path")).toString());
    m_lastIndex = static_cast<int>(m_mpv->propertyDouble(QStringLiteral("playlist-pos"), 0));
    const QString title = mediaTitle();
    const QString hw = hwdecCurrent();
    QString msg = title.isEmpty() ? tr("Playing") : title;
    if (!hw.isEmpty() && hw != QLatin1String("no"))
        msg += QStringLiteral("  ·  HW: %1").arg(hw);
    emit osd(msg, 2500);
}

} // namespace kp
