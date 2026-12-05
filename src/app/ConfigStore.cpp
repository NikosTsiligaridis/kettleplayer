// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/ConfigStore.h"

#include <QSettings>
#include <QLocale>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QFile>
#include <QDir>

namespace kp {

ConfigStore::ConfigStore() {
    QSettings::setDefaultFormat(QSettings::IniFormat);
}

int ConfigStore::volume() const {
    QSettings s;
    return s.value(QStringLiteral("audio/volume"), 100).toInt();
}
void ConfigStore::setVolume(int v) {
    QSettings s;
    s.setValue(QStringLiteral("audio/volume"), v);
}

bool ConfigStore::muted() const {
    QSettings s;
    return s.value(QStringLiteral("audio/muted"), false).toBool();
}
void ConfigStore::setMuted(bool m) {
    QSettings s;
    s.setValue(QStringLiteral("audio/muted"), m);
}

int ConfigStore::folderMode() const {
    QSettings s; return s.value(QStringLiteral("playback/folderMode"), 1).toInt();
}
void ConfigStore::setFolderMode(int m) {
    QSettings s; s.setValue(QStringLiteral("playback/folderMode"), m);
}
int ConfigStore::repeatMode() const {
    QSettings s; return s.value(QStringLiteral("playback/repeat"), 0).toInt();
}
void ConfigStore::setRepeatMode(int m) {
    QSettings s; s.setValue(QStringLiteral("playback/repeat"), m);
}
bool ConfigStore::shuffle() const {
    QSettings s; return s.value(QStringLiteral("playback/shuffle"), false).toBool();
}
void ConfigStore::setShuffle(bool on) {
    QSettings s; s.setValue(QStringLiteral("playback/shuffle"), on);
}

bool ConfigStore::trayIcon() const {
    QSettings s; return s.value(QStringLiteral("ui/trayIcon"), false).toBool();
}
void ConfigStore::setTrayIcon(bool on) {
    QSettings s; s.setValue(QStringLiteral("ui/trayIcon"), on);
}

bool ConfigStore::seekThumbnails() const {
    QSettings s; return s.value(QStringLiteral("ui/seekThumbnails"), true).toBool();
}
void ConfigStore::setSeekThumbnails(bool on) {
    QSettings s; s.setValue(QStringLiteral("ui/seekThumbnails"), on);
}

bool ConfigStore::dragWindowByVideo() const {
    QSettings s;
    return s.value(QStringLiteral("mouse/dragWindow"), true).toBool();
}
void ConfigStore::setDragWindowByVideo(bool on) {
    QSettings s;
    s.setValue(QStringLiteral("mouse/dragWindow"), on);
}

bool ConfigStore::preventScreensaver() const {
    QSettings s;
    return s.value(QStringLiteral("playback/preventScreensaver"), true).toBool();
}
void ConfigStore::setPreventScreensaver(bool on) {
    QSettings s;
    s.setValue(QStringLiteral("playback/preventScreensaver"), on);
}

bool ConfigStore::rememberPositions() const {
    QSettings s;
    return s.value(QStringLiteral("playback/rememberPositions"), true).toBool();
}
void ConfigStore::setRememberPositions(bool on) {
    QSettings s;
    s.setValue(QStringLiteral("playback/rememberPositions"), on);
}

QString ConfigStore::audioDevice() const {
    QSettings s; return s.value(QStringLiteral("audio/device"), QStringLiteral("auto")).toString();
}
void ConfigStore::setAudioDevice(const QString& name) {
    QSettings s; s.setValue(QStringLiteral("audio/device"), name);
}

QString ConfigStore::hwdecMode() const {
    QSettings s;
    return s.value(QStringLiteral("video/hwdec"), QStringLiteral("auto-safe")).toString();
}
void ConfigStore::setHwdecMode(const QString& m) {
    QSettings s; s.setValue(QStringLiteral("video/hwdec"), m);
}

double ConfigStore::defaultSubScale() const {
    QSettings s;
    return s.value(QStringLiteral("subtitles/scale"), 1.0).toDouble();
}
void ConfigStore::setDefaultSubScale(double sc) {
    QSettings s; s.setValue(QStringLiteral("subtitles/scale"), sc);
}

QStringList ConfigStore::subtitleLanguages() const {
    QSettings s;
    if (s.contains(QStringLiteral("subtitles/languages"))) {
        // An unquoted "el,en" in the INI reads back as a list; accept both forms.
        const QVariant v = s.value(QStringLiteral("subtitles/languages"));
        const QStringList raw = v.typeId() == QMetaType::QStringList
                                    ? v.toStringList()
                                    : v.toString().split(QLatin1Char(','), Qt::SkipEmptyParts);
        QStringList out;
        for (const QString& l : raw)
            if (!l.trimmed().isEmpty()) out << l.trimmed().toLower();
        return out;
    }
    QStringList def{QStringLiteral("en")};
    const QString sys = QLocale::system().name().section(QLatin1Char('_'), 0, 0).toLower();
    if (sys.size() == 2 && sys != QLatin1String("en") && sys != QLatin1String("c"))
        def << sys;
    return def;
}
void ConfigStore::setSubtitleLanguages(const QStringList& langs) {
    QStringList clean;
    for (const QString& l : langs) {
        const QString t = l.trimmed().toLower();
        if (!t.isEmpty() && !clean.contains(t)) clean << t;
    }
    QSettings s;
    // Empty = all languages (stored as "", not as an empty list, which INI can't express).
    if (clean.isEmpty())
        s.setValue(QStringLiteral("subtitles/languages"), QString());
    else
        s.setValue(QStringLiteral("subtitles/languages"), clean);
}

QString ConfigStore::whisperModel() const {
    QSettings s; return s.value(QStringLiteral("whisper/model"), QStringLiteral("small")).toString();
}
void ConfigStore::setWhisperModel(const QString& id) {
    QSettings s; s.setValue(QStringLiteral("whisper/model"), id);
}
QString ConfigStore::whisperLanguage() const {
    QSettings s; return s.value(QStringLiteral("whisper/language")).toString().trimmed().toLower();
}
void ConfigStore::setWhisperLanguage(const QString& code) {
    QSettings s; s.setValue(QStringLiteral("whisper/language"), code.trimmed().toLower());
}

QString ConfigStore::openSubtitlesApiKey() const {
    QSettings s; return s.value(QStringLiteral("subtitles/openSubtitlesApiKey")).toString().trimmed();
}
void ConfigStore::setOpenSubtitlesApiKey(const QString& key) {
    QSettings s;
    if (key.trimmed().isEmpty())
        s.remove(QStringLiteral("subtitles/openSubtitlesApiKey"));
    else
        s.setValue(QStringLiteral("subtitles/openSubtitlesApiKey"), key.trimmed());
    s.sync();
    // The file now holds a credential: owner-only (it is 0644 by default).
    QFile::setPermissions(s.fileName(), QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}

QString ConfigStore::screenshotDir() const {
    QSettings s;
    return s.value(QStringLiteral("capture/screenshotDir"),
                   QStringLiteral("~/Pictures")).toString();
}
void ConfigStore::setScreenshotDir(const QString& d) {
    QSettings s; s.setValue(QStringLiteral("capture/screenshotDir"), d);
}

int ConfigStore::seekSmall() const {
    QSettings s; return s.value(QStringLiteral("seek/small"), 5).toInt();
}
int ConfigStore::seekMedium() const {
    QSettings s; return s.value(QStringLiteral("seek/medium"), 60).toInt();
}
int ConfigStore::seekLarge() const {
    QSettings s; return s.value(QStringLiteral("seek/large"), 600).toInt();
}
void ConfigStore::setSeekSteps(int small, int medium, int large) {
    QSettings s;
    s.setValue(QStringLiteral("seek/small"), small);
    s.setValue(QStringLiteral("seek/medium"), medium);
    s.setValue(QStringLiteral("seek/large"), large);
}

int ConfigStore::seekMouse() const {
    QSettings s; return qBound(1, s.value(QStringLiteral("seek/mouse"), 5).toInt(), 3600);
}
void ConfigStore::setSeekMouse(int seconds) {
    QSettings s; s.setValue(QStringLiteral("seek/mouse"), qBound(1, seconds, 3600));
}

bool ConfigStore::seekKeyframes() const {
    QSettings s; return s.value(QStringLiteral("seek/keyframes"), false).toBool();
}
void ConfigStore::setSeekKeyframes(bool on) {
    QSettings s; s.setValue(QStringLiteral("seek/keyframes"), on);
}

bool ConfigStore::introPlayed() const {
    QSettings s; return s.value(QStringLiteral("intro/played"), false).toBool();
}
void ConfigStore::setIntroPlayed(bool on) {
    QSettings s; s.setValue(QStringLiteral("intro/played"), on);
}

QStringList ConfigStore::recentFiles() const {
    QSettings s;
    return s.value(QStringLiteral("recent/files")).toStringList();
}

void ConfigStore::addRecent(const QString& item) {
    if (item.isEmpty())
        return;
    QStringList list = recentFiles();
    list.removeAll(item);
    list.prepend(item);
    while (list.size() > kMaxRecent)
        list.removeLast();
    QSettings s;
    s.setValue(QStringLiteral("recent/files"), list);
}

void ConfigStore::clearRecent() {
    QSettings s;
    s.remove(QStringLiteral("recent/files"));
}

QByteArray ConfigStore::windowGeometry() const {
    QSettings s;
    return s.value(QStringLiteral("window/geometry")).toByteArray();
}
void ConfigStore::setWindowGeometry(const QByteArray& g) {
    QSettings s;
    s.setValue(QStringLiteral("window/geometry"), g);
}

QHash<QString, QString> ConfigStore::userBindings() const {
    QSettings s;
    s.beginGroup(QStringLiteral("hotkeys"));
    QHash<QString, QString> out;
    for (const QString& token : s.childKeys())
        out.insert(token, s.value(token).toString());
    s.endGroup();
    return out;
}

void ConfigStore::setUserBinding(const QString& token, const QString& keyChord) {
    QSettings s;
    s.beginGroup(QStringLiteral("hotkeys"));
    if (keyChord.isEmpty())
        s.remove(token);
    else
        s.setValue(token, keyChord);
    s.endGroup();
}

void ConfigStore::clearUserBindings() {
    QSettings s;
    s.remove(QStringLiteral("hotkeys"));
}

// ---- mouse -----------------------------------------------------------------
namespace {
const char* mouseKey(MouseSlot slot) {
    for (const MouseSlotInfo& i : mouseSlots())
        if (i.slot == slot)
            return i.key;
    return "";
}
} // namespace

QString ConfigStore::mouseAction(MouseSlot slot) const {
    QSettings s;
    const QString key = QStringLiteral("mouse/") + QLatin1String(mouseKey(slot));
    if (!s.contains(key))
        return mouseSlotDefault(slot);
    const QString v = s.value(key).toString();
    if (v == QLatin1String("none"))
        return {};
    return isMouseAction(v) ? v : mouseSlotDefault(slot);   // unknown (older/newer) → default
}

void ConfigStore::setMouseAction(MouseSlot slot, const QString& token) {
    QSettings s;
    const QString key = QStringLiteral("mouse/") + QLatin1String(mouseKey(slot));
    if (token == mouseSlotDefault(slot))
        s.remove(key);                                   // defaults stay unwritten
    else
        s.setValue(key, token.isEmpty() ? QStringLiteral("none") : token);
}

void ConfigStore::resetMouseActions() {
    QSettings s;
    s.remove(QStringLiteral("mouse"));
}

// ---- presets ---------------------------------------------------------------
static QString presetDir() {
    const QFileInfo cfg(QSettings().fileName());
    return cfg.absolutePath() + QStringLiteral("/presets");
}

static bool isSessionKey(const QString& key) {
    static const QStringList prefixes = {
        QStringLiteral("resume/"), QStringLiteral("recent/"), QStringLiteral("window/"),
        QStringLiteral("audio/volume"), QStringLiteral("audio/muted")};
    for (const QString& p : prefixes)
        if (key.startsWith(p))
            return true;
    return false;
}

bool ConfigStore::isValidPresetName(const QString& name) {
    static const QRegularExpression ok(QStringLiteral("^[\\w .()+-]{1,64}$"));
    return ok.match(name).hasMatch() && !name.startsWith(QLatin1Char('.'));
}

QStringList ConfigStore::presetNames() const {
    QStringList names;
    for (const QFileInfo& f : QDir(presetDir()).entryInfoList({QStringLiteral("*.ini")}, QDir::Files,
                                                               QDir::Name | QDir::IgnoreCase))
        names << f.completeBaseName();
    return names;
}

bool ConfigStore::savePreset(const QString& name) {
    if (!isValidPresetName(name) || !QDir().mkpath(presetDir()))
        return false;
    const QString path = presetDir() + QLatin1Char('/') + name + QStringLiteral(".ini");
    QFile::remove(path);
    QSettings cur;
    QSettings out(path, QSettings::IniFormat);
    for (const QString& k : cur.allKeys())
        if (!isSessionKey(k))
            out.setValue(k, cur.value(k));
    out.sync();
    return out.status() == QSettings::NoError;
}

bool ConfigStore::loadPreset(const QString& name) {
    if (!isValidPresetName(name))
        return false;
    const QString path = presetDir() + QLatin1Char('/') + name + QStringLiteral(".ini");
    if (!QFileInfo::exists(path))
        return false;
    QSettings cur;
    // Replace settings wholesale (keys absent from the preset revert to
    // defaults), keeping session state.
    for (const QString& k : cur.allKeys())
        if (!isSessionKey(k))
            cur.remove(k);
    QSettings in(path, QSettings::IniFormat);
    for (const QString& k : in.allKeys())
        if (!isSessionKey(k))
            cur.setValue(k, in.value(k));
    cur.sync();
    return true;
}

bool ConfigStore::deletePreset(const QString& name) {
    return isValidPresetName(name)
        && QFile::remove(presetDir() + QLatin1Char('/') + name + QStringLiteral(".ini"));
}

// Hash the path to a stable, filesystem-safe key.
QString ConfigStore::keyFor(const QString& path) {
    const QByteArray h = QCryptographicHash::hash(
        path.toUtf8(), QCryptographicHash::Sha1).toHex();
    return QStringLiteral("resume/") + QString::fromLatin1(h);
}

double ConfigStore::resumePosition(const QString& path) const {
    if (!rememberPositions())
        return -1;
    QSettings s;
    return s.value(keyFor(path) + QStringLiteral("/pos"), -1.0).toDouble();
}

void ConfigStore::saveResumePosition(const QString& path, double seconds,
                                     double duration) {
    if (!rememberPositions() || path.isEmpty())
        return;
    // Only meaningful for seekable local media of some length; don't store a
    // near-start or near-finished position (treat as "watched").
    if (duration <= 0 || seconds < 15.0 || seconds > duration - 10.0) {
        clearResume(path);
        return;
    }
    QSettings s;
    const QString k = keyFor(path);
    s.setValue(k + QStringLiteral("/pos"), seconds);
    s.setValue(k + QStringLiteral("/path"), path);   // for debuggability
}

void ConfigStore::clearResume(const QString& path) {
    QSettings s;
    s.remove(keyFor(path));
}

} // namespace kp
