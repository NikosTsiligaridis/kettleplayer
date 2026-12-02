// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QWidget>
#include <QList>

namespace kp {

// PotPlayer-style timeline: thin black track, yellow played portion, grey
// buffered range, round thumb, chapter ticks and A-B markers.
//  - Click ANYWHERE on the row → jump there (no need to hit the thumb).
//  - Drag → live scrubbing (fast keyframe seeks), exact seek on release.
//  - Hover → time tooltip at the cursor.  Wheel → step seek.
class SeekBar : public QWidget {
    Q_OBJECT
public:
    explicit SeekBar(QWidget* parent = nullptr);

    void setDuration(double seconds);
    void setPosition(double seconds);
    void setBuffered(double seconds);          // absolute end of cached range
    void setChapters(const QList<double>& starts);
    void setAbLoop(double a, double b);        // NaN = unset

    double duration() const { return m_duration; }
    // When a thumbnail preview handles hover, suppress the plain time tooltip.
    void setTimeTipEnabled(bool on) { m_timeTip = on; }
    bool isScrubbing() const { return m_dragging; }

    // Pure mapping helpers (unit-tested): x in widget coords ↔ seconds.
    static double timeForX(double x, double width, double margin, double duration);
    static double xForTime(double t, double width, double margin, double duration);

    QSize sizeHint() const override { return {300, 22}; }

signals:
    void seekRequested(double seconds, bool exact);
    void stepRequested(int direction);   // wheel: +1 forward, -1 back
    void hoverAt(double seconds, int localX);   // mouse over the bar (also while dragging)
    void hoverLeft();

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void enterEvent(QEnterEvent*) override;
    void leaveEvent(QEvent*) override;

private:
    double timeAt(double x) const;
    double xAt(double t) const;
    void showTimeTip(const QPoint& localPos);

    static constexpr double kMargin = 8.0;   // thumb radius room at both ends

    double m_duration = 0.0;
    double m_position = 0.0;
    double m_buffered = 0.0;
    double m_abA = -1.0, m_abB = -1.0;
    QList<double> m_chapters;
    bool m_dragging = false;
    bool m_hover = false;
    bool m_timeTip = true;
    double m_dragTime = 0.0;
    qint64 m_lastScrubMs = 0;
};

QString formatClock(double seconds);   // "hh:mm:ss" (PotPlayer style)

} // namespace kp
