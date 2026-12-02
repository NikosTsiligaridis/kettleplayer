// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/EndAction.h"

#include <QCoreApplication>

namespace kp {

QString endActionLabel(EndAction a) {
    switch (a) {
    case EndAction::Nothing:       return QCoreApplication::translate("EndAction", "Do nothing");
    case EndAction::ClosePlayback: return QCoreApplication::translate("EndAction", "Close playback");
    case EndAction::Exit:          return QCoreApplication::translate("EndAction", "Exit KettlePlayer");
    case EndAction::Suspend:       return QCoreApplication::translate("EndAction", "Sleep");
    case EndAction::PowerOff:      return QCoreApplication::translate("EndAction", "Shut down");
    }
    return {};
}

EndAction nextEndAction(EndAction a) {
    return static_cast<EndAction>((static_cast<int>(a) + 1) % 5);
}

bool playlistFinished(bool eofReached, int playlistPos, int playlistCount,
                      bool loopFile, bool loopPlaylist) {
    if (!eofReached || loopFile || loopPlaylist || playlistCount <= 0)
        return false;
    return playlistPos >= playlistCount - 1;
}

} // namespace kp
