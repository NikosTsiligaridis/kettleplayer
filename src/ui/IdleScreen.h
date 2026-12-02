// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QWidget>

namespace kp {

// Idle screen (near-black with the dim KettlePlayer mark + wordmark),
// shown over the video surface while nothing is loaded. Raster-painted on
// purpose: QPainter inside mpv's GL context picked up leftover GL state and
// rendered speckles/streaks. Transparent to mouse input so right-click,
// double-click and drag-&-drop still reach the video widget.
class IdleScreen : public QWidget {
    Q_OBJECT
public:
    explicit IdleScreen(QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent*) override;
};

} // namespace kp
