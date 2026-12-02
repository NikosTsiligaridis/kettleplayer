// SPDX-License-Identifier: GPL-3.0-or-later
#include "input/Hotkeys.h"

namespace kp {

// Default keymap — PotPlayer's well-known default shortcuts, so muscle memory
// carries over. Keys are QKeySequence portable text.
static const KeyBinding kDefaults[] = {
    // Transport
    {"Space",        "play-pause"},
    {"F4",           "stop"},
    {"PgDown",       "next"},
    {"PgUp",         "prev"},

    // Seeking
    {"Right",        "seek-forward"},
    {"Left",         "seek-backward"},
    {"Ctrl+Right",   "seek-forward-med"},
    {"Ctrl+Left",    "seek-backward-med"},
    {"Shift+Right",  "seek-forward-large"},
    {"Shift+Left",   "seek-backward-large"},
    {"F",            "frame-step"},
    {"D",            "frame-back-step"},
    {"Ctrl+Shift+Left",  "prev-keyframe"},
    {"Ctrl+Shift+Right", "next-keyframe"},
    {"G",            "jump-to-time"},

    // Speed
    {"C",            "speed-up"},
    {"X",            "speed-down"},
    {"Z",            "speed-reset"},

    // Volume
    {"Up",           "volume-up"},
    {"Down",         "volume-down"},
    {"M",            "mute"},

    // Streams
    {"Alt+V",        "cycle-video"},
    {"V",            "cycle-video"},
    {"Alt+A",        "cycle-audio"},
    {"A",            "cycle-audio"},
    {"Alt+L",        "cycle-subtitle"},
    {"Alt+H",        "toggle-subtitles"},
    {"Alt+O",        "load-subtitle"},

    // Subtitle sync & style (PotPlayer defaults)
    {".",            "sub-sync-inc"},
    {">",            "sub-sync-inc"},
    {",",            "sub-sync-dec"},
    {"<",            "sub-sync-dec"},
    {"/",            "sub-sync-reset"},
    {"Alt+PgUp",     "sub-size-inc"},
    {"Alt+PgDown",   "sub-size-dec"},
    {"Alt+B",        "sub-bold"},
    {"Alt+Up",       "sub-pos-up"},
    {"Alt+Down",     "sub-pos-down"},
    {"Alt+Home",     "sub-pos-reset"},

    // Audio sync (PotPlayer defaults)
    {"Shift+.",      "aud-sync-inc"},
    {"Shift+,",      "aud-sync-dec"},
    {"Shift+/",      "aud-sync-reset"},

    // A-B repeat
    {"[",            "ab-set-a"},
    {"]",            "ab-set-b"},
    {"\\",           "ab-clear"},

    // Panels
    {"F6",           "toggle-playlist"},
    {"F7",           "toggle-control-panel"},
    {"Shift+PgUp",   "prev-chapter"},
    {"Shift+PgDown", "next-chapter"},
    // Playlist (sorting works hidden too; editing needs the playlist shown)
    {"Ctrl+1",       "playlist-sort-asc"},
    {"Ctrl+2",       "playlist-sort-desc"},
    {"Ctrl+3",       "playlist-sort-name"},    // PotPlayer: Title (titles are file names here)
    {"Ctrl+4",       "playlist-sort-name"},
    {"Ctrl+5",       "playlist-sort-ext"},
    {"Ctrl+6",       "playlist-sort-size"},
    {"Ctrl+8",       "playlist-sort-date"},
    {"Ctrl+9",       "playlist-sort-random"},
    {"Ctrl+0",       "playlist-sort-folder"},
    {"Ctrl+Up",      "playlist-move-up"},
    {"Ctrl+Down",    "playlist-move-down"},
    {"Ctrl+End",     "playlist-move-to-end"},
    {"Del",          "playlist-remove"},
    {"Shift+Del",    "trash-files"},

    // Video frame (PotPlayer defaults; numpad keys need NumLock)
    {"Num+9",         "zoom-in"},
    {"Num+1",         "zoom-out"},
    {"Num+5",         "frame-reset"},
    {"Num+6",         "stretch-h"},
    {"Num+4",         "compress-h"},
    {"Num+8",         "stretch-v"},
    {"Num+2",         "compress-v"},
    {"Ctrl+Num+4",    "pan-left"},
    {"Ctrl+Num+6",    "pan-right"},
    {"Ctrl+Num+8",    "pan-up"},
    {"Ctrl+Num+2",    "pan-down"},
    {"Alt+K",         "cycle-rotation"},
    {"Ctrl+Z",        "flip-horizontal"},
    {"Ctrl+P",        "flip-vertical"},
    {"Ctrl+I",        "cycle-deinterlace"},
    {"Ctrl+Num+5",    "frame-reset"},

    // Color controls (PotPlayer defaults)
    {"W",            "brightness-down"},
    {"E",            "brightness-up"},
    {"R",            "contrast-down"},
    {"T",            "contrast-up"},
    {"Y",            "saturation-down"},
    {"U",            "saturation-up"},
    {"I",            "hue-down"},
    {"O",            "hue-up"},
    {"Q",            "color-reset"},

    // Capture
    {"Ctrl+E",       "screenshot-source"},
    {"Ctrl+Alt+E",   "screenshot-window"},

    // Window / view
    {"Return",       "toggle-fullscreen"},
    {"Enter",        "toggle-fullscreen"},
    {"Ctrl+Return",  "toggle-fullscreen-stretch"},
    {"Ctrl+Enter",   "toggle-fullscreen-stretch"},
    {"Esc",          "exit-fullscreen"},
    {"Ctrl+F6",      "cycle-aspect"},
    {"1",            "window-half"},
    {"2",            "window-normal"},
    {"3",            "window-one-and-half"},
    {"4",            "window-double"},
    {"5",            "window-max"},

    // Open / info / quit
    {"F3",           "open-files"},
    {"F2",           "open-folder"},
    {"Ctrl+U",       "open-url"},
    {"Ctrl+O",       "open-files"},
    {"Ctrl+Y",       "reopen-last"},
    {"Tab",          "show-playback-info"},
    {"Ctrl+F1",      "show-playback-info"},
    {"Shift+Tab",    "show-short-info"},
    {"Shift+Backtab", "show-short-info"},     // what Qt reports for Shift+Tab
    {"Ctrl+T",       "toggle-stay-on-top"},
    {"Ctrl+Alt+A",   "cycle-end-action"},
    {"F5",           "preferences"},
    {"Alt+F4",       "quit"},
    {"Ctrl+Q",       "quit"},
};

const KeyBinding* defaultKeymap(int* count) {
    if (count)
        *count = static_cast<int>(sizeof(kDefaults) / sizeof(kDefaults[0]));
    return kDefaults;
}

} // namespace kp
