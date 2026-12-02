// SPDX-License-Identifier: GPL-3.0-or-later
#include "platform/ScreenSaverInhibitor.h"
#include "engine/MpvWidget.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDebug>

namespace kp {

namespace {
const char* kService = "org.freedesktop.ScreenSaver";
const char* kPath = "/org/freedesktop/ScreenSaver";
const char* kIface = "org.freedesktop.ScreenSaver";
}

ScreenSaverInhibitor::ScreenSaverInhibitor(MpvWidget* mpv, QObject* parent)
    : QObject(parent) {
    connect(mpv, &MpvWidget::propertyChanged, this, &ScreenSaverInhibitor::onProperty);
    for (const char* p : {"pause", "idle-active", "vo-configured"})
        mpv->observeProperty(QString::fromLatin1(p));
}

ScreenSaverInhibitor::~ScreenSaverInhibitor() {
    release();
}

bool ScreenSaverInhibitor::shouldInhibit(bool enabled, bool paused, bool idle, bool hasVideo) {
    return enabled && !paused && !idle && hasVideo;
}

void ScreenSaverInhibitor::setEnabled(bool on) {
    m_enabled = on;
    reevaluate();
}

void ScreenSaverInhibitor::onProperty(const QString& name, const QVariant& v) {
    if (name == QLatin1String("pause")) m_paused = v.toBool();
    else if (name == QLatin1String("idle-active")) m_idle = v.toBool();
    else if (name == QLatin1String("vo-configured")) m_hasVideo = v.toBool();
    else return;
    reevaluate();
}

void ScreenSaverInhibitor::reevaluate() {
    if (qEnvironmentVariableIsSet("KP_DIAG"))
        qWarning().noquote() << QStringLiteral("[kettle] inhibitor: enabled=%1 paused=%2 idle=%3 video=%4 cookie=%5 pending=%6")
            .arg(m_enabled).arg(m_paused).arg(m_idle).arg(m_hasVideo).arg(m_cookie).arg(m_pending);
    if (shouldInhibit(m_enabled, m_paused, m_idle, m_hasVideo))
        inhibit();
    else
        release();
}

void ScreenSaverInhibitor::inhibit() {
    if (m_cookie != 0 || m_pending)
        return;
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QString::fromLatin1(kService), QString::fromLatin1(kPath),
        QString::fromLatin1(kIface), QStringLiteral("Inhibit"));
    msg << QStringLiteral("KettlePlayer") << QStringLiteral("Playing video");
    m_pending = true;
    auto* w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* call) {
        QDBusPendingReply<uint> reply = *call;
        m_pending = false;
        if (reply.isError()) {
            qWarning() << "screensaver inhibit failed:" << reply.error().message();
        } else {
            m_cookie = reply.value();
            // State may have changed while the call was in flight.
            if (!shouldInhibit(m_enabled, m_paused, m_idle, m_hasVideo))
                release();
        }
        call->deleteLater();
    });
}

void ScreenSaverInhibitor::release() {
    if (m_cookie == 0)
        return;
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QString::fromLatin1(kService), QString::fromLatin1(kPath),
        QString::fromLatin1(kIface), QStringLiteral("UnInhibit"));
    msg << m_cookie;
    // Async (like Inhibit) so a failure is reported instead of silently ignored.
    auto* w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [](QDBusPendingCallWatcher* call) {
        if (call->isError())
            qWarning() << "screensaver uninhibit failed:" << call->error().message();
        call->deleteLater();
    });
    m_cookie = 0;
}

} // namespace kp
