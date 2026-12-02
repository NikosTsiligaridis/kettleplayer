// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/IdleScreen.h"
#include "ui/Glyphs.h"

#include <QPainter>
#include <QFontMetrics>

namespace kp {

IdleScreen::IdleScreen(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_OpaquePaintEvent);
}

void IdleScreen::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.fillRect(rect(), palette::idleBg);

    QFont f = font();
    f.setPixelSize(std::clamp(height() / 12, 18, 44));
    const QFontMetrics fm(f);
    const QString word = QStringLiteral("KettlePlayer");
    const int d = fm.height() * 2;                  // mark size
    const int gap = d / 3;
    const int wordW = fm.horizontalAdvance(word);
    const QPointF origin(width() / 2.0 - (d + gap + wordW) / 2.0, height() / 2.0 - d / 2.0);

    // Our own mark (not PotPlayer's circle-and-play) in the dim idle grey.
    paintKettleMark(p, QRectF(origin, QSizeF(d, d)), palette::idleMark, palette::idleBg);

    p.setFont(f);
    p.setPen(palette::idleMark);
    p.drawText(QRectF(origin.x() + d + gap, origin.y(), wordW + 4, d),
               Qt::AlignVCenter | Qt::AlignLeft, word);
}

} // namespace kp
