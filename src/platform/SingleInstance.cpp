// SPDX-License-Identifier: GPL-3.0-or-later
#include "platform/SingleInstance.h"

#include <QLocalServer>
#include <QLocalSocket>
#include <QDataStream>
#include <unistd.h>

namespace kp {

SingleInstance::SingleInstance(const QString& key, QObject* parent)
    : QObject(parent) {
    m_name = QStringLiteral("%1-%2").arg(key).arg(static_cast<uint>(getuid()));
}

bool SingleInstance::sendToRunning(const QStringList& args) {
    QLocalSocket socket;
    socket.connectToServer(m_name);
    if (!socket.waitForConnected(300))
        return false;   // no primary instance

    QByteArray payload;
    QDataStream out(&payload, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << args;

    socket.write(payload);
    socket.flush();
    socket.waitForBytesWritten(300);
    socket.disconnectFromServer();
    return true;
}

bool SingleInstance::startServer() {
    // Clear any stale socket left by a crashed previous instance.
    QLocalServer::removeServer(m_name);

    m_server = new QLocalServer(this);
    if (!m_server->listen(m_name))
        return false;

    connect(m_server, &QLocalServer::newConnection, this, [this] {
        QLocalSocket* c = m_server->nextPendingConnection();
        if (!c)
            return;
        connect(c, &QLocalSocket::readyRead, this, [this, c] {
            QDataStream in(c);
            in.setVersion(QDataStream::Qt_6_0);
            QStringList args;
            in >> args;
            if (!args.isEmpty() || in.status() == QDataStream::Ok)
                emit messageReceived(args);
            c->deleteLater();
        });
        connect(c, &QLocalSocket::disconnected, c, &QLocalSocket::deleteLater);
    });
    return true;
}

} // namespace kp
