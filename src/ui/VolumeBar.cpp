// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/VolumeBar.h"
#include "ui/Glyphs.h"

#include <QPainter>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QToolTip>

namespace kp {

VolumeBar::VolumeBar(QWidget* parent) : QWidget(parent) {
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    setFixedSize(sizeHint());
}

void VolumeBar::setVolume(int v) {
    v = std::clamp(v, 0, 130);
    if (v != m_volume) { m_volume = v; update(); }
}

int VolumeBar::valueAt(double x) const {
    const double span = width() - 2 * kMargin;
    const double frac = std::clamp((x - kMargin) / span, 0.0, 1.0);
    return static_cast<int>(std::lround(frac * kMax));
}

void VolumeBar::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), palette::chrome);
    const double cy = height() / 2.0;
    const QRectF track(kMargin, cy - 2, width() - 2 * kMargin, 4);
    p.setPen(QPen(QColor(0x30, 0x30, 0x30), 1));
    p.setBrush(palette::track);
    p.drawRoundedRect(track.adjusted(-0.5, -0.5, 0.5, 0.5), 2, 2);
    const double frac = std::min(1.0, m_volume / double(kMax));
    QRectF fill = track;
    fill.setWidth(track.width() * frac);
    p.setPen(Qt::NoPen);
    p.setBrush(m_muted ? palette::buffered : palette::accent);
    p.drawRoundedRect(fill, 2, 2);
    p.setBrush(palette::glyph);
    p.setPen(QPen(QColor(0, 0, 0, 160), 1));
    p.drawEllipse(QPointF(track.left() + track.width() * frac, cy), 4.5, 4.5);
}

void VolumeBar::mousePressEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) return QWidget::mousePressEvent(e);
    m_dragging = true;
    emit volumeRequested(valueAt(e->position().x()));
    QToolTip::showText(e->globalPosition().toPoint(),
                       QStringLiteral("%1%").arg(valueAt(e->position().x())), this);
}

void VolumeBar::mouseMoveEvent(QMouseEvent* e) {
    if (m_dragging) {
        emit volumeRequested(valueAt(e->position().x()));
        QToolTip::showText(e->globalPosition().toPoint(),
                           QStringLiteral("%1%").arg(valueAt(e->position().x())), this);
    }
}

void VolumeBar::mouseReleaseEvent(QMouseEvent*) { m_dragging = false; }

void VolumeBar::wheelEvent(QWheelEvent* e) {
    const int dy = e->angleDelta().y();
    if (dy != 0)
        emit volumeRequested(std::clamp(m_volume + (dy > 0 ? 5 : -5), 0, 130));
    e->accept();
}

} // namespace kp
