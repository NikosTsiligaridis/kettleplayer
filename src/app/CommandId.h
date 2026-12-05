// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QHash>

namespace kp {

// Every user-triggerable action. IDs mirror the PotPlayer menu/hotkey surface.
// New features extend this enum rather than inventing a parallel scheme.
enum class Command {
    None = 0,

    // Open / sources
    OpenFiles,
    OpenFolder,
    OpenUrl,
    ReopenLast,

    // Transport
    PlayPause,
    Stop,
    Next,
    Prev,

    // Seeking (step sizes resolved from config; defaults mirror PotPlayer)
    SeekForward,         // Right
    SeekBackward,        // Left
    SeekForwardMed,      // Ctrl+Right
    SeekBackwardMed,     // Ctrl+Left
    SeekForwardLarge,    // Shift+Right
    SeekBackwardLarge,   // Shift+Left
    FrameStep,           // F
    FrameBackStep,       // D
    PrevKeyframe,        // Ctrl+Shift+Left
    NextKeyframe,        // Ctrl+Shift+Right
    JumpToTime,          // G

    // Speed
    SpeedUp,             // C
    SpeedDown,           // X
    SpeedReset,          // Z

    // Audio level
    VolumeUp,            // Up
    VolumeDown,          // Down
    Mute,                // M

    // Stream selection
    CycleVideo,          // Alt+V
    CycleAudio,          // Alt+A
    CycleSubtitle,       // Alt+L
    ToggleSubtitles,     // Alt+H
    LoadSubtitle,        // Alt+O
    DownloadSubtitles,   // online search/download, unbound by default
    WhisperSubtitles,    // generate with Whisper on/off, unbound by default

    // Subtitle sync & style
    SubSyncInc,          // . or >
    SubSyncDec,          // , or <
    SubSyncReset,        // /
    SubSizeInc,          // Alt+PgUp
    SubSizeDec,          // Alt+PgDown
    SubBold,             // Alt+B
    SubPosUp,            // Alt+Up
    SubPosDown,          // Alt+Down
    SubPosReset,         // Alt+Home

    // Audio sync
    AudSyncInc,          // Shift+.
    AudSyncDec,          // Shift+,
    AudSyncReset,        // Shift+/

    // A-B repeat
    AbSetA,              // key: [
    AbSetB,              // key: ]
    AbClear,             // key: backslash

    // Playlist / bookmarks
    TogglePlaylist,      // F6
    CycleRepeat,         // (menu / playlist toolbar)
    SortPlaylistName,    // (playlist menu)
    SortPlaylistNameDesc,// (playlist menu)
    ToggleShuffle,       // (menu / playlist toolbar)
    ToggleControlPanel,  // F7
    PrevChapter,         // Shift+PgUp
    NextChapter,         // Shift+PgDown
    SortPlaylistAsc,     // Ctrl+1 (direction, re-sorts by the last key)
    SortPlaylistDesc,    // Ctrl+2
    SortPlaylistExt,     // Ctrl+5
    SortPlaylistSize,    // Ctrl+6
    SortPlaylistDate,    // Ctrl+8
    SortPlaylistRandom,  // Ctrl+9
    SortPlaylistFolder,  // Ctrl+0
    PlaylistMoveUp,      // Ctrl+Up    (selected playlist items, playlist shown)
    PlaylistMoveDown,    // Ctrl+Down
    PlaylistMoveToEnd,   // Ctrl+End
    PlaylistRemove,      // Del
    TrashFiles,          // Shift+Del: selected playlist items, else the playing file

    // Video frame
    ZoomIn,              // Num+9
    ZoomOut,             // Num+1
    FrameReset,          // Num+5
    StretchH,            // Num+6
    CompressH,           // Num+4
    StretchV,            // Num+8
    CompressV,           // Num+2
    PanLeft,             // Ctrl+Num+4
    PanRight,            // Ctrl+Num+6
    PanUp,               // Ctrl+Num+8
    PanDown,             // Ctrl+Num+2
    CycleRotation,       // Alt+K
    FlipHorizontal,      // Ctrl+Z
    FlipVertical,        // Ctrl+P
    CycleDeinterlace,    // Ctrl+I
    ToggleHwdec,         // H/W·S/W badge click; unbound by default

    // Color controls
    BrightnessDown,      // W
    BrightnessUp,        // E
    ContrastDown,        // R
    ContrastUp,          // T
    SaturationDown,      // Y
    SaturationUp,        // U
    HueDown,             // I
    HueUp,               // O
    ColorReset,          // Q

    // Capture
    ScreenshotSource,    // Ctrl+E  (decoded frame, with subs)
    ScreenshotWindow,    // Ctrl+Alt+E (rendered frame)

    // Window / view
    ToggleFullscreen,    // Enter
    ToggleFullscreenStretch, // Ctrl+Enter
    ExitFullscreen,      // Esc
    CycleAspect,         // Ctrl+F6
    WindowHalf,          // 1
    WindowNormal,        // 2
    WindowOneAndHalf,    // 3
    WindowDouble,        // 4
    WindowMax,           // 5

    // OSD / info
    ShowPlaybackInfo,    // Tab, Ctrl+F1
    ShowShortInfo,       // Shift+Tab
    ToggleStayOnTop,     // Ctrl+T
    ShowContextMenu,     // right click (mouse settings)
    CycleEndAction,      // Ctrl+Alt+A (when playlist ends)
    Preferences,         // F5

    Quit,                // Alt+F4
};

// Stable string tokens used in the keymap file and logs.
inline const QHash<QString, Command>& commandTokens() {
    static const QHash<QString, Command> m = {
        {"open-files", Command::OpenFiles},
        {"open-folder", Command::OpenFolder},
        {"open-url", Command::OpenUrl},
        {"reopen-last", Command::ReopenLast},
        {"play-pause", Command::PlayPause},
        {"stop", Command::Stop},
        {"next", Command::Next},
        {"prev", Command::Prev},
        {"seek-forward", Command::SeekForward},
        {"seek-backward", Command::SeekBackward},
        {"seek-forward-med", Command::SeekForwardMed},
        {"seek-backward-med", Command::SeekBackwardMed},
        {"seek-forward-large", Command::SeekForwardLarge},
        {"seek-backward-large", Command::SeekBackwardLarge},
        {"frame-step", Command::FrameStep},
        {"frame-back-step", Command::FrameBackStep},
        {"speed-up", Command::SpeedUp},
        {"speed-down", Command::SpeedDown},
        {"speed-reset", Command::SpeedReset},
        {"volume-up", Command::VolumeUp},
        {"volume-down", Command::VolumeDown},
        {"mute", Command::Mute},
        {"cycle-video", Command::CycleVideo},
        {"cycle-audio", Command::CycleAudio},
        {"cycle-subtitle", Command::CycleSubtitle},
        {"toggle-subtitles", Command::ToggleSubtitles},
        {"load-subtitle", Command::LoadSubtitle},
        {"download-subtitles", Command::DownloadSubtitles},
        {"whisper-subtitles", Command::WhisperSubtitles},
        {"sub-sync-inc", Command::SubSyncInc},
        {"sub-sync-dec", Command::SubSyncDec},
        {"sub-sync-reset", Command::SubSyncReset},
        {"sub-size-inc", Command::SubSizeInc},
        {"sub-size-dec", Command::SubSizeDec},
        {"sub-bold", Command::SubBold},
        {"sub-pos-up", Command::SubPosUp},
        {"sub-pos-down", Command::SubPosDown},
        {"sub-pos-reset", Command::SubPosReset},
        {"aud-sync-inc", Command::AudSyncInc},
        {"aud-sync-dec", Command::AudSyncDec},
        {"aud-sync-reset", Command::AudSyncReset},
        {"ab-set-a", Command::AbSetA},
        {"ab-set-b", Command::AbSetB},
        {"ab-clear", Command::AbClear},
        {"toggle-playlist", Command::TogglePlaylist},
        {"cycle-repeat", Command::CycleRepeat},
        {"playlist-sort-name", Command::SortPlaylistName},
        {"playlist-sort-name-desc", Command::SortPlaylistNameDesc},
        {"toggle-shuffle", Command::ToggleShuffle},
        {"toggle-control-panel", Command::ToggleControlPanel},
        {"prev-chapter", Command::PrevChapter},
        {"next-chapter", Command::NextChapter},
        {"zoom-in", Command::ZoomIn},
        {"zoom-out", Command::ZoomOut},
        {"frame-reset", Command::FrameReset},
        {"stretch-h", Command::StretchH},
        {"compress-h", Command::CompressH},
        {"stretch-v", Command::StretchV},
        {"compress-v", Command::CompressV},
        {"pan-left", Command::PanLeft},
        {"pan-right", Command::PanRight},
        {"pan-up", Command::PanUp},
        {"pan-down", Command::PanDown},
        {"cycle-rotation", Command::CycleRotation},
        {"flip-horizontal", Command::FlipHorizontal},
        {"flip-vertical", Command::FlipVertical},
        {"cycle-deinterlace", Command::CycleDeinterlace},
        {"toggle-hwdec", Command::ToggleHwdec},
        {"brightness-down", Command::BrightnessDown},
        {"brightness-up", Command::BrightnessUp},
        {"contrast-down", Command::ContrastDown},
        {"contrast-up", Command::ContrastUp},
        {"saturation-down", Command::SaturationDown},
        {"saturation-up", Command::SaturationUp},
        {"hue-down", Command::HueDown},
        {"hue-up", Command::HueUp},
        {"color-reset", Command::ColorReset},
        {"screenshot-source", Command::ScreenshotSource},
        {"screenshot-window", Command::ScreenshotWindow},
        {"toggle-fullscreen", Command::ToggleFullscreen},
        {"toggle-fullscreen-stretch", Command::ToggleFullscreenStretch},
        {"exit-fullscreen", Command::ExitFullscreen},
        {"cycle-aspect", Command::CycleAspect},
        {"window-half", Command::WindowHalf},
        {"window-normal", Command::WindowNormal},
        {"window-one-and-half", Command::WindowOneAndHalf},
        {"window-double", Command::WindowDouble},
        {"window-max", Command::WindowMax},
        {"show-playback-info", Command::ShowPlaybackInfo},
        {"cycle-end-action", Command::CycleEndAction},
        {"preferences", Command::Preferences},
        {"quit", Command::Quit},
        {"prev-keyframe", Command::PrevKeyframe},
        {"next-keyframe", Command::NextKeyframe},
        {"jump-to-time", Command::JumpToTime},
        {"playlist-sort-asc", Command::SortPlaylistAsc},
        {"playlist-sort-desc", Command::SortPlaylistDesc},
        {"playlist-sort-ext", Command::SortPlaylistExt},
        {"playlist-sort-size", Command::SortPlaylistSize},
        {"playlist-sort-date", Command::SortPlaylistDate},
        {"playlist-sort-random", Command::SortPlaylistRandom},
        {"playlist-sort-folder", Command::SortPlaylistFolder},
        {"playlist-move-up", Command::PlaylistMoveUp},
        {"playlist-move-down", Command::PlaylistMoveDown},
        {"playlist-move-to-end", Command::PlaylistMoveToEnd},
        {"playlist-remove", Command::PlaylistRemove},
        {"trash-files", Command::TrashFiles},
        {"show-short-info", Command::ShowShortInfo},
        {"toggle-stay-on-top", Command::ToggleStayOnTop},
        {"context-menu", Command::ShowContextMenu},
    };
    return m;
}

inline Command commandFromToken(const QString& token) {
    return commandTokens().value(token, Command::None);
}

} // namespace kp
