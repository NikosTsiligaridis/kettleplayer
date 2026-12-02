// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/Glyphs.h"

#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QFont>
#include <cmath>

namespace kp {

namespace {
struct Unit {
    QRectF b;
    QPointF operator()(qreal x, qreal y) const {
        return {b.left() + x * b.width(), b.top() + y * b.height()};
    }
    QRectF rect(qreal x0, qreal y0, qreal x1, qreal y1) const {
        return QRectF((*this)(x0, y0), (*this)(x1, y1));
    }
};
} // namespace

void paintGlyph(QPainter& p, Glyph g, const QRectF& box, const QColor& color) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const Unit u{box};
    const qreal sw = std::max<qreal>(1.25, box.width() * 0.11);
    QPen pen(color, sw, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    auto fill = [&](const QPolygonF& poly) {
        p.setPen(Qt::NoPen); p.setBrush(color); p.drawPolygon(poly);
    };
    auto stroke = [&]() { p.setPen(pen); p.setBrush(Qt::NoBrush); };

    switch (g) {
    case Glyph::Play:
        fill(QPolygonF{{u(0.22, 0.10), u(0.22, 0.90), u(0.90, 0.50)}});
        break;
    case Glyph::Pause:
        p.setPen(Qt::NoPen); p.setBrush(color);
        p.drawRect(u.rect(0.20, 0.12, 0.40, 0.88));
        p.drawRect(u.rect(0.60, 0.12, 0.80, 0.88));
        break;
    case Glyph::Stop:
        p.setPen(Qt::NoPen); p.setBrush(color);
        p.drawRect(u.rect(0.16, 0.16, 0.84, 0.84));
        break;
    case Glyph::Prev:
        p.setPen(Qt::NoPen); p.setBrush(color);
        p.drawRect(u.rect(0.12, 0.14, 0.25, 0.86));
        fill(QPolygonF{{u(0.88, 0.12), u(0.88, 0.88), u(0.28, 0.50)}});
        break;
    case Glyph::Next:
        p.setPen(Qt::NoPen); p.setBrush(color);
        p.drawRect(u.rect(0.75, 0.14, 0.88, 0.86));
        fill(QPolygonF{{u(0.12, 0.12), u(0.12, 0.88), u(0.72, 0.50)}});
        break;
    case Glyph::Open:   // eject
        fill(QPolygonF{{u(0.10, 0.60), u(0.90, 0.60), u(0.50, 0.12)}});
        p.drawRect(u.rect(0.10, 0.72, 0.90, 0.88));
        break;
    case Glyph::Playlist:
        stroke();
        for (qreal y : {0.22, 0.50, 0.78})
            p.drawLine(u(0.12, y), u(0.88, y));
        break;
    case Glyph::ControlPanel: {   // three sliders
        stroke();
        const qreal xs[] = {0.22, 0.50, 0.78};
        const qreal knob[] = {0.35, 0.68, 0.45};
        for (int i = 0; i < 3; ++i) {
            p.drawLine(u(xs[i], 0.10), u(xs[i], 0.90));
            p.setPen(Qt::NoPen); p.setBrush(color);
            p.drawRoundedRect(QRectF(u(xs[i] - 0.12, knob[i] - 0.07),
                                     u(xs[i] + 0.12, knob[i] + 0.07)), 1, 1);
            stroke();
        }
        break;
    }
    case Glyph::Subtitles: {
        stroke();
        p.drawRoundedRect(u.rect(0.06, 0.18, 0.94, 0.82), box.width() * 0.12, box.width() * 0.12);
        p.drawLine(u(0.24, 0.62), u(0.52, 0.62));
        p.drawLine(u(0.60, 0.62), u(0.76, 0.62));
        p.drawLine(u(0.24, 0.42), u(0.40, 0.42));
        p.drawLine(u(0.48, 0.42), u(0.76, 0.42));
        break;
    }
    case Glyph::Streams: {   // stacked layers
        stroke();
        p.drawRoundedRect(u.rect(0.26, 0.12, 0.90, 0.60), 1.5, 1.5);
        p.drawPolyline(QPolygonF{{u(0.10, 0.36), u(0.10, 0.88), u(0.70, 0.88)}});
        break;
    }
    case Glyph::Speaker:
    case Glyph::SpeakerMuted: {
        fill(QPolygonF{{u(0.08, 0.36), u(0.28, 0.36), u(0.52, 0.12), u(0.52, 0.88),
                        u(0.28, 0.64), u(0.08, 0.64)}});
        stroke();
        if (g == Glyph::Speaker) {
            p.drawArc(QRectF(u(0.42, 0.30), u(0.74, 0.70)), -55 * 16, 110 * 16);
            p.drawArc(QRectF(u(0.42, 0.10), u(0.98, 0.90)), -55 * 16, 110 * 16);
        } else {
            p.drawLine(u(0.66, 0.34), u(0.94, 0.66));
            p.drawLine(u(0.94, 0.34), u(0.66, 0.66));
        }
        break;
    }
    case Glyph::Menu:
        stroke();
        p.drawPolyline(QPolygonF{{u(0.18, 0.36), u(0.50, 0.68), u(0.82, 0.36)}});
        break;
    case Glyph::Pin:
    case Glyph::PinActive: {
        stroke();
        const QRectF head = u.rect(0.30, 0.06, 0.70, 0.46);
        if (g == Glyph::PinActive) { p.setBrush(color); }
        p.drawEllipse(head);
        p.drawLine(u(0.50, 0.46), u(0.50, 0.94));
        break;
    }
    case Glyph::Minimize:
        stroke();
        p.drawLine(u(0.12, 0.80), u(0.88, 0.80));
        break;
    case Glyph::Maximize:
        stroke();
        p.drawRect(u.rect(0.12, 0.12, 0.88, 0.88));
        break;
    case Glyph::Restore:
        stroke();
        p.drawRect(u.rect(0.10, 0.32, 0.68, 0.90));
        p.drawPolyline(QPolygonF{{u(0.32, 0.32), u(0.32, 0.10), u(0.90, 0.10),
                                  u(0.90, 0.68), u(0.68, 0.68)}});
        break;
    case Glyph::Fullscreen:
        stroke();
        p.drawPolyline(QPolygonF{{u(0.10, 0.38), u(0.10, 0.10), u(0.38, 0.10)}});
        p.drawPolyline(QPolygonF{{u(0.62, 0.10), u(0.90, 0.10), u(0.90, 0.38)}});
        p.drawPolyline(QPolygonF{{u(0.90, 0.62), u(0.90, 0.90), u(0.62, 0.90)}});
        p.drawPolyline(QPolygonF{{u(0.38, 0.90), u(0.10, 0.90), u(0.10, 0.62)}});
        break;
    case Glyph::Close:
        stroke();
        p.drawLine(u(0.14, 0.14), u(0.86, 0.86));
        p.drawLine(u(0.86, 0.14), u(0.14, 0.86));
        break;
    case Glyph::Add:
        stroke();
        p.drawLine(u(0.50, 0.12), u(0.50, 0.88));
        p.drawLine(u(0.12, 0.50), u(0.88, 0.50));
        break;
    case Glyph::Remove:
        stroke();
        p.drawLine(u(0.12, 0.50), u(0.88, 0.50));
        break;
    case Glyph::Folder:
        stroke();
        p.drawPolygon(QPolygonF{{u(0.06, 0.20), u(0.38, 0.20), u(0.48, 0.32), u(0.94, 0.32),
                                 u(0.94, 0.84), u(0.06, 0.84)}});
        break;
    case Glyph::Link:
        stroke();
        p.drawRoundedRect(QRectF(u(0.04, 0.32), u(0.56, 0.68)), box.width() * 0.17, box.width() * 0.17);
        p.drawRoundedRect(QRectF(u(0.44, 0.32), u(0.96, 0.68)), box.width() * 0.17, box.width() * 0.17);
        break;
    case Glyph::Trash:
        stroke();
        p.drawLine(u(0.10, 0.24), u(0.90, 0.24));
        p.drawLine(u(0.38, 0.10), u(0.62, 0.10));
        p.drawPolyline(QPolygonF{{u(0.20, 0.24), u(0.26, 0.92), u(0.74, 0.92), u(0.80, 0.24)}});
        break;
    case Glyph::Repeat:
    case Glyph::RepeatOne: {
        stroke();
        p.drawPolyline(QPolygonF{{u(0.10, 0.56), u(0.10, 0.28), u(0.84, 0.28)}});
        p.drawPolyline(QPolygonF{{u(0.90, 0.44), u(0.90, 0.72), u(0.16, 0.72)}});
        fill(QPolygonF{{u(0.72, 0.14), u(0.94, 0.28), u(0.72, 0.42)}});
        fill(QPolygonF{{u(0.28, 0.58), u(0.06, 0.72), u(0.28, 0.86)}});
        if (g == Glyph::RepeatOne) {
            QFont f; f.setPixelSize(std::max(6, int(box.height() * 0.42))); f.setBold(true);
            p.setFont(f); p.setPen(color);
            p.drawText(QRectF(u(0.30, 0.28), u(0.70, 0.72)), Qt::AlignCenter, QStringLiteral("1"));
        }
        break;
    }
    case Glyph::Shuffle:
        stroke();
        p.drawPolyline(QPolygonF{{u(0.06, 0.26), u(0.30, 0.26), u(0.70, 0.74), u(0.86, 0.74)}});
        p.drawPolyline(QPolygonF{{u(0.06, 0.74), u(0.30, 0.74), u(0.70, 0.26), u(0.86, 0.26)}});
        fill(QPolygonF{{u(0.80, 0.12), u(0.98, 0.26), u(0.80, 0.40)}});
        fill(QPolygonF{{u(0.80, 0.60), u(0.98, 0.74), u(0.80, 0.88)}});
        break;
    }
    p.restore();
}

void paintKettleMark(QPainter& p, const QRectF& box, const QColor& body, const QColor& cutout) {
    // Work in the SVG's 256-unit space; the mark itself spans ~[24..204]^2.
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.translate(box.topLeft());
    p.scale(box.width() / 180.0, box.height() / 180.0);
    p.translate(-24, -36);

    QPainterPath handle;
    handle.moveTo(90, 104);
    handle.cubicTo(90, 48, 172, 48, 172, 104);
    p.setPen(QPen(body, 15, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawPath(handle);

    p.setPen(Qt::NoPen);
    p.setBrush(body);
    p.drawPolygon(QPolygonF{{74, 150}, {34, 116}, {28, 128}, {66, 178}});   // spout

    QPainterPath pot;   // body
    pot.moveTo(76, 204);
    pot.lineTo(186, 204);
    pot.quadTo(200, 204, 198, 190);
    pot.lineTo(186, 124);
    pot.quadTo(178, 96, 131, 96);
    pot.quadTo(84, 96, 76, 124);
    pot.lineTo(64, 190);
    pot.quadTo(62, 204, 76, 204);
    p.drawPath(pot);

    p.setBrush(cutout);
    p.drawPolygon(QPolygonF{{114, 126}, {114, 178}, {158, 152}});          // play
    p.restore();
}

} // namespace kp
