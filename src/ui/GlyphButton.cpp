// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/GlyphButton.h"

#include <QPainter>
#include <QEnterEvent>

namespace kp {

GlyphButton::GlyphButton(Glyph glyph, Style style, QWidget* parent)
    : QAbstractButton(parent), m_glyph(glyph), m_style(style),
      m_glyphPx(style == Style::Tile ? 12.0 : 13.0) {
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);          // keys belong to the player, not buttons
    setAttribute(Qt::WA_Hover, true);
}

QSize GlyphButton::sizeHint() const {
    return m_style == Style::Tile ? QSize(41, 40) : QSize(23, 22);
}

void GlyphButton::enterEvent(QEnterEvent* e) {
    m_hover = true; update(); QAbstractButton::enterEvent(e);
}

void GlyphButton::leaveEvent(QEvent* e) {
    m_hover = false; update(); QAbstractButton::leaveEvent(e);
}

void GlyphButton::paintEvent(QPaintEvent*) {
    QPainter p(this);
    QColor glyphColor;

    if (m_style == Style::Tile) {
        QColor bg = palette::chrome;
        if (isDown()) bg = palette::tilePressed;
        else if (m_hover && isEnabled()) bg = palette::tileHover;
        p.fillRect(rect(), bg);
        glyphColor = isEnabled() ? palette::glyph : palette::glyphDisabled;
    } else {
        if (!isEnabled()) glyphColor = palette::glyphDisabled;
        else if (isChecked() || m_hover || isDown()) glyphColor = palette::accent;
        else glyphColor = palette::text;
    }

    const Glyph g = (isChecked() && m_hasCheckedGlyph) ? m_checkedGlyph : m_glyph;
    const QRectF box(QPointF(width() / 2.0 - m_glyphPx / 2.0, height() / 2.0 - m_glyphPx / 2.0),
                     QSizeF(m_glyphPx, m_glyphPx));
    paintGlyph(p, g, box, glyphColor);
}

} // namespace kp
