// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QString>

namespace kp {

// Mouse buttons and wheel directions on the video that can each run a
// command, like PotPlayer's Preferences → Mouse page.
enum class MouseSlot {
    LeftClick,
    LeftDoubleClick,
    RightClick,
    MiddleClick,
    MiddleDoubleClick,
    BackClick,       // side button "back" (X1)
    ForwardClick,    // side button "forward" (X2)
    WheelUp,
    WheelDown,
    WheelLeft,       // wheel tilt / horizontal scroll
    WheelRight,
};

struct MouseSlotInfo {
    MouseSlot slot;
    const char* key;         // settings key, e.g. "left-click"
    QString label;           // "Left click"
    QString defaultToken;    // command token; empty = nothing
};
const QList<MouseSlotInfo>& mouseSlots();
QString mouseSlotDefault(MouseSlot slot);

// The actions offered for a mouse slot: command token + label. The first entry
// (empty token) is "Nothing".
struct MouseAction {
    QString token;
    QString label;
};
const QList<MouseAction>& mouseActions();
bool isMouseAction(const QString& token);   // empty counts (= nothing)

} // namespace kp
