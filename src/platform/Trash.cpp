// SPDX-License-Identifier: GPL-3.0-or-later
#include "platform/Trash.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <QFile>

#include <fcntl.h>
#include <unistd.h>

namespace kp {

bool runningInFlatpak() {
    static const bool inside = QFile::exists(QStringLiteral("/.flatpak-info"));
    return inside;
}

static bool trashViaPortal(const QString& path) {
    const int fd = ::open(QFile::encodeName(path).constData(), O_PATH | O_CLOEXEC);
    if (fd < 0)
        return false;
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.portal.Desktop"), QStringLiteral("/org/freedesktop/portal/desktop"),
        QStringLiteral("org.freedesktop.portal.Trash"), QStringLiteral("TrashFile"));
    msg << QVariant::fromValue(QDBusUnixFileDescriptor(fd));   // the descriptor is duplicated
    ::close(fd);
    const QDBusReply<uint> reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 15000);
    return reply.isValid() && reply.value() == 1;
}

bool moveToTrash(const QString& path) {
    if (runningInFlatpak())
        return trashViaPortal(path);
    return QFile::moveToTrash(path);
}

} // namespace kp
