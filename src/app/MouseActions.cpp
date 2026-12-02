// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/MouseActions.h"

#include <QObject>

namespace kp {

const QList<MouseSlotInfo>& mouseSlots() {
    // Defaults follow PotPlayer: click pauses, double-click goes fullscreen,
    // right click opens the menu, middle click shows the playlist, wheel = volume.
    static const QList<MouseSlotInfo> list{
        {MouseSlot::LeftClick, "left-click", QObject::tr("Left click"), QStringLiteral("play-pause")},
        {MouseSlot::LeftDoubleClick, "left-double-click", QObject::tr("Left double-click"),
         QStringLiteral("toggle-fullscreen")},
        {MouseSlot::RightClick, "right-click", QObject::tr("Right click"), QStringLiteral("context-menu")},
        {MouseSlot::MiddleClick, "middle-click", QObject::tr("Middle click"), QStringLiteral("toggle-playlist")},
        {MouseSlot::MiddleDoubleClick, "middle-double-click", QObject::tr("Middle double-click"), QString()},
        {MouseSlot::BackClick, "back-button", QObject::tr("Back button (side)"), QStringLiteral("prev")},
        {MouseSlot::ForwardClick, "forward-button", QObject::tr("Forward button (side)"), QStringLiteral("next")},
        {MouseSlot::WheelUp, "wheel-up", QObject::tr("Wheel up"), QStringLiteral("volume-up")},
        {MouseSlot::WheelDown, "wheel-down", QObject::tr("Wheel down"), QStringLiteral("volume-down")},
        {MouseSlot::WheelLeft, "wheel-left", QObject::tr("Wheel tilt left"), QStringLiteral("seek-backward")},
        {MouseSlot::WheelRight, "wheel-right", QObject::tr("Wheel tilt right"), QStringLiteral("seek-forward")},
    };
    return list;
}

QString mouseSlotDefault(MouseSlot slot) {
    for (const MouseSlotInfo& i : mouseSlots())
        if (i.slot == slot)
            return i.defaultToken;
    return {};
}

const QList<MouseAction>& mouseActions() {
    static const QList<MouseAction> actions{
        {QString(), QObject::tr("Nothing")},
        {QStringLiteral("play-pause"), QObject::tr("Play / Pause")},
        {QStringLiteral("stop"), QObject::tr("Stop")},
        {QStringLiteral("toggle-fullscreen"), QObject::tr("Fullscreen")},
        {QStringLiteral("context-menu"), QObject::tr("Context menu")},
        {QStringLiteral("toggle-playlist"), QObject::tr("Show / hide playlist")},
        {QStringLiteral("toggle-control-panel"), QObject::tr("Show / hide control panel")},
        {QStringLiteral("prev"), QObject::tr("Previous file")},
        {QStringLiteral("next"), QObject::tr("Next file")},
        {QStringLiteral("seek-backward"), QObject::tr("Seek backward")},
        {QStringLiteral("seek-forward"), QObject::tr("Seek forward")},
        {QStringLiteral("volume-up"), QObject::tr("Volume up")},
        {QStringLiteral("volume-down"), QObject::tr("Volume down")},
        {QStringLiteral("mute"), QObject::tr("Mute")},
        {QStringLiteral("frame-back-step"), QObject::tr("Previous frame")},
        {QStringLiteral("frame-step"), QObject::tr("Next frame")},
        {QStringLiteral("speed-down"), QObject::tr("Speed down")},
        {QStringLiteral("speed-up"), QObject::tr("Speed up")},
        {QStringLiteral("screenshot-source"), QObject::tr("Screenshot")},
        {QStringLiteral("show-playback-info"), QObject::tr("Playback info")},
        {QStringLiteral("toggle-stay-on-top"), QObject::tr("Stay on top")},
    };
    return actions;
}

bool isMouseAction(const QString& token) {
    for (const MouseAction& a : mouseActions())
        if (a.token == token)
            return true;
    return false;
}

} // namespace kp
