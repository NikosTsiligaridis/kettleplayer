// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ui/Glyphs.h"

#include <QAbstractButton>

namespace kp {

// Chrome button in PotPlayer's two styles:
//  Tile  — transport buttons (41×40): white glyph on a square tile; the tile
//          lightens on hover and darkens when pressed.
//  Glyph — small chrome icons (title bar, bottom-right toggles): grey glyph
//          that turns yellow on hover and while checked.
class GlyphButton : public QAbstractButton {
    Q_OBJECT
public:
    enum class Style { Tile, Glyph };

    GlyphButton(Glyph glyph, Style style, QWidget* parent = nullptr);

    void setGlyph(Glyph g) { m_glyph = g; update(); }
    void setCheckedGlyph(Glyph g) { m_checkedGlyph = g; m_hasCheckedGlyph = true; update(); }
    void setGlyphSize(qreal px) { m_glyphPx = px; update(); }

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent*) override;
    void enterEvent(QEnterEvent*) override;
    void leaveEvent(QEvent*) override;

private:
    Glyph m_glyph;
    Glyph m_checkedGlyph = Glyph::Play;
    bool m_hasCheckedGlyph = false;
    Style m_style;
    qreal m_glyphPx;
    bool m_hover = false;
};

} // namespace kp
