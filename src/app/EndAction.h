// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

namespace kp {

// PotPlayer "When Playback Finished" (Ctrl+Alt+A), applied when the whole
// playlist has finished. Session-only on purpose: a forgotten "Shut down"
// must not survive a restart.
enum class EndAction { Nothing = 0, ClosePlayback, Exit, Suspend, PowerOff };

QString endActionLabel(EndAction a);
EndAction nextEndAction(EndAction a);

// True when playback reached the end of the last item and nothing will play
// next (no repeat). mpv keeps the last frame open at EOF (keep-open=yes).
bool playlistFinished(bool eofReached, int playlistPos, int playlistCount,
                      bool loopFile, bool loopPlaylist);

} // namespace kp
