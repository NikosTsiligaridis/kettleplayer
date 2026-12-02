// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColor>
#include <QRectF>

class QPainter;

namespace kp {

// Vector glyphs for the player chrome, drawn with QPainter so they stay crisp
// at any (fractional) scale. Our own drawings — PotPlayer's layout and colour
// language, not its bitmaps.
enum class Glyph {
    Play, Pause, Stop, Prev, Next, Open,
    Playlist, ControlPanel, Subtitles, Streams,
    Speaker, SpeakerMuted,
    Menu,          // small chevron-down for the title-bar app menu
    Pin, PinActive, Minimize, Maximize, Restore, Fullscreen, Close,
    Add, Folder, Link, Remove, Trash, Repeat, RepeatOne, Shuffle,
};

void paintGlyph(QPainter& p, Glyph g, const QRectF& box, const QColor& color);

// The KettlePlayer mark (kettle carrying a play button) without its tile, in
// two colours: `body` for the kettle, `cutout` for the play triangle. Same
// geometry as packaging/icons/kettleplayer.svg.
void paintKettleMark(QPainter& p, const QRectF& box, const QColor& body, const QColor& cutout);

namespace palette {
inline const QColor chrome{0x1e, 0x1e, 0x1e};      // title + bottom bar
inline const QColor chromeEdge{0x11, 0x11, 0x11};  // separators
inline const QColor tileHover{0x2c, 0x2c, 0x2c};
inline const QColor tilePressed{0x12, 0x12, 0x12};
inline const QColor glyph{0xf0, 0xf0, 0xf0};
inline const QColor glyphDisabled{0x3b, 0x3b, 0x3b};
inline const QColor accent{0xfa, 0xe1, 0x00};      // PotPlayer yellow
inline const QColor text{0xc8, 0xc8, 0xc8};
inline const QColor textDim{0x86, 0x86, 0x86};
inline const QColor track{0x00, 0x00, 0x00};       // seek/volume track
inline const QColor buffered{0x44, 0x44, 0x44};
inline const QColor idleBg{0x12, 0x12, 0x12};
inline const QColor idleMark{0x3a, 0x3a, 0x3a};
} // namespace palette

} // namespace kp
