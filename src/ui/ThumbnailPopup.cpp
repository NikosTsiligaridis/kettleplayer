// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ThumbnailPopup.h"
#include "ui/SeekBar.h"
#include "ui/Glyphs.h"

#include <QPainter>
#include <QFontMetrics>

namespace kp {

namespace {
constexpr int kPad = 3;
constexpr int kLabelH = 22;
}

ThumbnailPopup::ThumbnailPopup(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    hide();
    updateSize();
}

void ThumbnailPopup::setTime(double seconds) {
    m_time = formatClock(seconds);
    update();
}

void ThumbnailPopup::setImage(const QImage& image) {
    m_image = image;
    updateSize();
    update();
}

// Fixed on-screen width regardless of the rendered pixel size (the frame is
// rendered at the highest screen scale, so it stays sharp on any screen).
static QSize displaySize(const QImage& img, int width) {
    if (img.isNull() || img.width() <= 0)
        return {width, 0};
    return {width, std::max(1, img.height() * width / img.width())};
}

void ThumbnailPopup::updateSize() {
    const QSize img = displaySize(m_image, m_imageW);
    resize(img.width() + 2 * kPad, img.height() + (img.height() ? kPad : 0) + kLabelH + kPad);
}

void ThumbnailPopup::placeAt(int centerX, int bottomY) {
    const QWidget* p = parentWidget();
    int x = centerX - width() / 2;
    if (p) x = std::clamp(x, 4, std::max(4, p->width() - width() - 4));
    move(x, bottomY - height());
    raise();
}

void ThumbnailPopup::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(0x3a, 0x3a, 0x3a), 1));
    p.setBrush(QColor(0x1e, 0x1e, 0x1e));
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);

    int y = kPad;
    if (!m_image.isNull()) {
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        const QRect target(QPoint(kPad, kPad), displaySize(m_image, m_imageW));
        p.drawImage(target, m_image);
        y = target.bottom() + 1 + kPad;
    }
    QFont f = font();
    f.setPixelSize(13);
    f.setBold(true);
    p.setFont(f);
    p.setPen(palette::accent);
    p.drawText(QRect(0, y, width(), kLabelH), Qt::AlignCenter, m_time);
}

} // namespace kp
