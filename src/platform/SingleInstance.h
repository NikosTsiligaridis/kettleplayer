// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QStringList>

class QLocalServer;

namespace kp {

// Single-instance coordination. The first process becomes the server;
// later launches forward their argv to it (so files open in the running window)
// unless /new was passed. Keyed per-user so different users don't collide.
class SingleInstance : public QObject {
    Q_OBJECT
public:
    explicit SingleInstance(const QString& key, QObject* parent = nullptr);

    // Try to hand `args` to an already-running instance. True if delivered.
    bool sendToRunning(const QStringList& args);

    // Become the primary instance (listen for forwarded launches).
    bool startServer();

signals:
    void messageReceived(const QStringList& args);

private:
    QString m_name;
    QLocalServer* m_server = nullptr;
};

} // namespace kp
