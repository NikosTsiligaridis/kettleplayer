// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/Osd.h"

#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QFontMetrics>

namespace kp {

Osd::Osd(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setAttribute(Qt::WA_TranslucentBackground);
    hide();

    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, &Osd::hideNow);
}

void Osd::showMessage(const QString& text, int milliseconds) {
    m_text = text;
    show();
    raise();
    update();
    m_timer->start(milliseconds);
}

void Osd::hideNow() {
    hide();
}

void Osd::paintEvent(QPaintEvent*) {
    if (m_text.isEmpty())
        return;

    // PotPlayer-style OSD: plain white text with a dark outline, top-left,
    // no background box. Scales with the video height; supports multiple lines.
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    QFont f = font();
    f.setPixelSize(std::clamp(height() / 24, 14, 34));
    f.setBold(true);
    const QFontMetrics fm(f);
    const int margin = std::clamp(height() / 40, 10, 28);

    QPainterPath path;
    int y = margin + fm.ascent();
    for (const QString& line : m_text.split(QLatin1Char('\n'))) {
        path.addText(margin, y, f, line);
        y += fm.lineSpacing();
    }
    p.setPen(QPen(QColor(0, 0, 0, 220), std::max(3.0, f.pixelSize() / 7.0),
                  Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);                      // outline
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255));
    p.drawPath(path);                      // fill
}

} // namespace kp
