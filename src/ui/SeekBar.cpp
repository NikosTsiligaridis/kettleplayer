// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/SeekBar.h"
#include "ui/Glyphs.h"

#include <QPainter>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QToolTip>
#include <QDateTime>
#include <cmath>

namespace kp {

QString formatClock(double seconds) {
    if (!(seconds > 0) || std::isnan(seconds))
        seconds = 0;
    const qint64 t = static_cast<qint64>(seconds);
    return QStringLiteral("%1:%2:%3")
        .arg(t / 3600, 2, 10, QLatin1Char('0'))
        .arg((t % 3600) / 60, 2, 10, QLatin1Char('0'))
        .arg(t % 60, 2, 10, QLatin1Char('0'));
}

double SeekBar::timeForX(double x, double width, double margin, double duration) {
    const double span = width - 2 * margin;
    if (duration <= 0 || span <= 0)
        return 0.0;
    const double frac = std::clamp((x - margin) / span, 0.0, 1.0);
    return frac * duration;
}

double SeekBar::xForTime(double t, double width, double margin, double duration) {
    const double span = width - 2 * margin;
    if (duration <= 0 || span <= 0)
        return margin;
    return margin + std::clamp(t / duration, 0.0, 1.0) * span;
}

SeekBar::SeekBar(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    setMinimumHeight(22);
}

double SeekBar::timeAt(double x) const { return timeForX(x, width(), kMargin, m_duration); }
double SeekBar::xAt(double t) const { return xForTime(t, width(), kMargin, m_duration); }

void SeekBar::setDuration(double s) { if (s != m_duration) { m_duration = std::max(0.0, s); update(); } }
void SeekBar::setPosition(double s) { if (!m_dragging && s != m_position) { m_position = s; update(); } }
void SeekBar::setBuffered(double s) { if (s != m_buffered) { m_buffered = s; update(); } }
void SeekBar::setChapters(const QList<double>& c) { m_chapters = c; update(); }
void SeekBar::setAbLoop(double a, double b) {
    m_abA = std::isnan(a) ? -1.0 : a;
    m_abB = std::isnan(b) ? -1.0 : b;
    update();
}

void SeekBar::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), palette::chrome);

    const double cy = height() / 2.0;
    const double trackH = (m_hover || m_dragging) ? 6.0 : 4.0;
    const QRectF track(kMargin, cy - trackH / 2, width() - 2 * kMargin, trackH);

    // Track, buffered, played.
    p.setPen(QPen(QColor(0x30, 0x30, 0x30), 1));
    p.setBrush(palette::track);
    p.drawRoundedRect(track.adjusted(-0.5, -0.5, 0.5, 0.5), trackH / 2, trackH / 2);
    p.setPen(Qt::NoPen);
    if (m_duration > 0) {
        const double shown = m_dragging ? m_dragTime : m_position;
        if (m_buffered > shown) {
            QRectF buf = track;
            buf.setLeft(xAt(shown));
            buf.setRight(xAt(m_buffered));
            p.setBrush(palette::buffered);
            p.drawRect(buf);
        }
        // A-B loop region.
        if (m_abA >= 0 && m_abB > m_abA) {
            QRectF ab = track;
            ab.setLeft(xAt(m_abA)); ab.setRight(xAt(m_abB));
            p.setBrush(QColor(0xfa, 0xe1, 0x00, 60));
            p.drawRect(ab.adjusted(0, -3, 0, 3));
        }
        QRectF played = track;
        played.setRight(xAt(shown));
        p.setBrush(palette::accent);
        p.drawRoundedRect(played, trackH / 2, trackH / 2);

        // Chapter ticks.
        p.setBrush(QColor(0xe0, 0xe0, 0xe0));
        for (double c : m_chapters)
            if (c > 0.5 && c < m_duration - 0.5)
                p.drawRect(QRectF(xAt(c) - 1, track.top() - 2, 2, track.height() + 4));
        // A / B markers.
        p.setBrush(palette::accent);
        for (double m : {m_abA, m_abB})
            if (m >= 0)
                p.drawRect(QRectF(xAt(m) - 1.5, track.top() - 4, 3, track.height() + 8));

        // Thumb.
        const double r = (m_hover || m_dragging) ? 6.5 : 5.0;
        p.setBrush((m_hover || m_dragging) ? palette::accent : palette::glyph);
        p.setPen(QPen(QColor(0, 0, 0, 160), 1));
        p.drawEllipse(QPointF(xAt(shown), cy), r, r);
    }
}

void SeekBar::showTimeTip(const QPoint& localPos) {
    if (m_duration <= 0)
        return;
    emit hoverAt(timeAt(localPos.x()), localPos.x());
    if (!m_timeTip)
        return;
    const QPoint g = mapToGlobal(QPoint(localPos.x(), 0)) - QPoint(0, 34);
    QToolTip::showText(g, formatClock(timeAt(localPos.x())), this);
}

void SeekBar::mousePressEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton || m_duration <= 0) {
        QWidget::mousePressEvent(e);
        return;
    }
    m_dragging = true;
    m_dragTime = timeAt(e->position().x());
    emit seekRequested(m_dragTime, false);           // jump immediately
    m_lastScrubMs = QDateTime::currentMSecsSinceEpoch();
    showTimeTip(e->position().toPoint());
    update();
    e->accept();
}

void SeekBar::mouseMoveEvent(QMouseEvent* e) {
    if (m_dragging) {
        m_dragTime = timeAt(e->position().x());
        // Throttle live scrub seeks (keyframe seeks are cheap but not free).
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now - m_lastScrubMs >= 40) {
            emit seekRequested(m_dragTime, false);
            m_lastScrubMs = now;
        }
        update();
    }
    showTimeTip(e->position().toPoint());
    QWidget::mouseMoveEvent(e);
}

void SeekBar::mouseReleaseEvent(QMouseEvent* e) {
    if (m_dragging && e->button() == Qt::LeftButton) {
        m_dragging = false;
        m_dragTime = timeAt(e->position().x());
        m_position = m_dragTime;
        emit seekRequested(m_dragTime, true);         // exact final position
        update();
        e->accept();
        return;
    }
    QWidget::mouseReleaseEvent(e);
}

void SeekBar::wheelEvent(QWheelEvent* e) {
    const int dy = e->angleDelta().y();
    if (dy != 0 && m_duration > 0) {
        emit stepRequested(dy > 0 ? +1 : -1);
        e->accept();
        return;
    }
    QWidget::wheelEvent(e);
}

void SeekBar::enterEvent(QEnterEvent* e) { m_hover = true; update(); QWidget::enterEvent(e); }
void SeekBar::leaveEvent(QEvent* e) {
    m_hover = false; QToolTip::hideText(); update();
    emit hoverLeft();
    QWidget::leaveEvent(e);
}

} // namespace kp
