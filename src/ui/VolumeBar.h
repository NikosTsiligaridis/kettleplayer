// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QWidget>

namespace kp {

// Compact PotPlayer-style volume slider (yellow on black). Click anywhere or
// drag to set; wheel steps by 5. Range 0..max (max may exceed 100 = boost).
class VolumeBar : public QWidget {
    Q_OBJECT
public:
    explicit VolumeBar(QWidget* parent = nullptr);

    void setVolume(int v);
    void setMuted(bool m) { m_muted = m; update(); }
    int volume() const { return m_volume; }

    QSize sizeHint() const override { return {74, 22}; }

signals:
    void volumeRequested(int volume);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;

private:
    int valueAt(double x) const;
    static constexpr double kMargin = 5.0;
    static constexpr int kMax = 100;
    int m_volume = 100;
    bool m_muted = false;
    bool m_dragging = false;
};

} // namespace kp
