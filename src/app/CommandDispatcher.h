// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/CommandId.h"

#include <QObject>
#include <QHash>
#include <functional>

namespace kp {

// Central routing point: anything that can trigger an action (hotkeys, menus,
// mouse gestures, the tray) calls dispatch(Command). Handlers are registered by
// the owning widgets (MainWindow, PlayerController) so new UI surfaces reuse the
// same command set without re-wiring.
class CommandDispatcher : public QObject {
    Q_OBJECT
public:
    using Handler = std::function<void()>;

    explicit CommandDispatcher(QObject* parent = nullptr) : QObject(parent) {}

    void registerHandler(Command cmd, Handler fn) {
        m_handlers.insert(cmd, std::move(fn));
    }

    bool dispatch(Command cmd) {
        auto it = m_handlers.constFind(cmd);
        if (it == m_handlers.constEnd())
            return false;
        (*it)();
        emit dispatched(cmd);
        return true;
    }

    bool hasHandler(Command cmd) const { return m_handlers.contains(cmd); }

signals:
    void dispatched(Command cmd);

private:
    QHash<Command, Handler> m_handlers;
};

} // namespace kp
