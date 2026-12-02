// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QWidget>
#include <QImage>

namespace kp {

// Preview shown above the seek bar while hovering: the frame (once the
// thumbnailer delivers it) with the hover time underneath. Overlay child of
// the video widget; transparent to the mouse.
class ThumbnailPopup : public QWidget {
    Q_OBJECT
public:
    explicit ThumbnailPopup(QWidget* parent = nullptr);

    void setTime(double seconds);
    void setImage(const QImage& image);       // keeps showing the last frame until a new one arrives
    void clearImage() { m_image = QImage(); updateSize(); }
    void placeAt(int centerX, int bottomY);   // in parent coordinates

protected:
    void paintEvent(QPaintEvent*) override;

private:
    void updateSize();
    QImage m_image;
    QString m_time;
    int m_imageW = 240;
};

} // namespace kp
