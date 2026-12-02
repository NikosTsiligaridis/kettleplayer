// SPDX-License-Identifier: GPL-3.0-or-later
#include "platform/Mpris.h"
#include "engine/PlayerController.h"
#include "engine/MpvWidget.h"

#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QDBusMessage>
#include <QWidget>
#include <QDebug>

namespace kp {

static const char* kPath = "/org/mpris/MediaPlayer2";

MprisService::MprisService(PlayerController* player, QWidget* window, QObject* parent)
    : QObject(parent), m_player(player), m_window(window) {
    new MprisRootAdaptor(this);
    new MprisPlayerAdaptor(this);

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.registerObject(QString::fromLatin1(kPath), this)) {
        qWarning() << "MPRIS: failed to register object";
        return;
    }
    if (!bus.registerService(QStringLiteral("org.mpris.MediaPlayer2.kettleplayer")))
        qWarning() << "MPRIS: failed to register service name (another instance?)";

    connect(m_player, &PlayerController::playStateChanged,
            this, &MprisService::onPlayStateChanged);
    connect(m_player, &PlayerController::positionChanged,
            this, &MprisService::onPositionChanged);
}

void MprisService::emitPlayerPropertiesChanged(const QVariantMap& changed) {
    QDBusMessage msg = QDBusMessage::createSignal(
        QString::fromLatin1(kPath),
        QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("PropertiesChanged"));
    msg << QStringLiteral("org.mpris.MediaPlayer2.Player")
        << changed << QStringList();
    QDBusConnection::sessionBus().send(msg);
}

void MprisService::onPlayStateChanged(bool /*paused*/) {
    QVariantMap m;
    // PlaybackStatus + Metadata may both change around load.
    for (auto* adaptor : findChildren<MprisPlayerAdaptor*>()) {
        m.insert(QStringLiteral("PlaybackStatus"), adaptor->playbackStatus());
        m.insert(QStringLiteral("Metadata"), adaptor->metadata());
        break;
    }
    emitPlayerPropertiesChanged(m);
}

void MprisService::onPositionChanged(double /*pos*/, double duration) {
    if (!qFuzzyCompare(duration + 1.0, m_duration + 1.0)) {
        m_duration = duration;
        QVariantMap m;
        for (auto* adaptor : findChildren<MprisPlayerAdaptor*>()) {
            m.insert(QStringLiteral("Metadata"), adaptor->metadata());
            break;
        }
        emitPlayerPropertiesChanged(m);
    }
}

// ---- root adaptor -----------------------------------------------------------
MprisRootAdaptor::MprisRootAdaptor(MprisService* s)
    : QDBusAbstractAdaptor(s), m_s(s) {}

QStringList MprisRootAdaptor::supportedUriSchemes() const {
    return {QStringLiteral("file"), QStringLiteral("http"), QStringLiteral("https"),
            QStringLiteral("ftp"), QStringLiteral("rtsp"), QStringLiteral("rtmp")};
}

QStringList MprisRootAdaptor::supportedMimeTypes() const {
    return {QStringLiteral("video/x-matroska"), QStringLiteral("video/mp4"),
            QStringLiteral("video/webm"), QStringLiteral("audio/mpeg"),
            QStringLiteral("audio/flac"), QStringLiteral("audio/x-wav")};
}

void MprisRootAdaptor::Raise() {
    if (QWidget* w = m_s->window()) {
        w->showNormal();
        w->raise();
        w->activateWindow();
    }
}

void MprisRootAdaptor::Quit() {
    if (QWidget* w = m_s->window())
        w->close();
}

// ---- player adaptor ---------------------------------------------------------
MprisPlayerAdaptor::MprisPlayerAdaptor(MprisService* s)
    : QDBusAbstractAdaptor(s), m_s(s) {
    setAutoRelaySignals(true);
}

QString MprisPlayerAdaptor::playbackStatus() const {
    if (m_s->player()->currentPath().isEmpty())
        return QStringLiteral("Stopped");
    return m_s->player()->paused() ? QStringLiteral("Paused")
                                   : QStringLiteral("Playing");
}

double MprisPlayerAdaptor::rate() const { return m_s->player()->speed(); }
void MprisPlayerAdaptor::setRate(double r) { m_s->player()->setSpeed(r); }

QVariantMap MprisPlayerAdaptor::metadata() const {
    QVariantMap m;
    m.insert(QStringLiteral("mpris:trackid"),
             QVariant::fromValue(QDBusObjectPath("/org/mpris/MediaPlayer2/track/0")));
    const double dur = m_s->player()->duration();
    if (dur > 0)
        m.insert(QStringLiteral("mpris:length"),
                 static_cast<qlonglong>(dur * 1e6));
    const QString title = m_s->player()->mediaTitle();
    if (!title.isEmpty())
        m.insert(QStringLiteral("xesam:title"), title);
    const QString path = m_s->player()->currentPath();
    if (!path.isEmpty())
        m.insert(QStringLiteral("xesam:url"), path);
    return m;
}

double MprisPlayerAdaptor::volume() const {
    return m_s->player()->volume() / 100.0;
}
void MprisPlayerAdaptor::setVolume(double v) {
    m_s->player()->setVolume(static_cast<int>(v * 100.0));
}

qlonglong MprisPlayerAdaptor::position() const {
    return static_cast<qlonglong>(m_s->player()->timePos() * 1e6);
}

void MprisPlayerAdaptor::Next() { m_s->player()->next(); }
void MprisPlayerAdaptor::Previous() { m_s->player()->prev(); }
void MprisPlayerAdaptor::Pause() {
    m_s->player()->mpvWidget()->setProperty(QStringLiteral("pause"), true);
}
void MprisPlayerAdaptor::PlayPause() { m_s->player()->playPause(); }
void MprisPlayerAdaptor::Stop() { m_s->player()->stop(); }
void MprisPlayerAdaptor::Play() { m_s->player()->play(); }
void MprisPlayerAdaptor::Seek(qlonglong offsetUs) {
    m_s->player()->seekRelative(offsetUs / 1e6);
}
void MprisPlayerAdaptor::SetPosition(const QDBusObjectPath&, qlonglong posUs) {
    m_s->player()->mpvWidget()->command(
        {QStringLiteral("seek"), QString::number(posUs / 1e6),
         QStringLiteral("absolute")});
}
void MprisPlayerAdaptor::OpenUri(const QString& uri) {
    m_s->player()->open({uri});
}

} // namespace kp
