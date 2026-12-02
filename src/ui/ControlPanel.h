// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDockWidget>

class QSlider;
class QLabel;
class QFormLayout;

namespace kp {

class MpvWidget;
class PlayerController;

// Live-adjust dock (F7): color (brightness/contrast/saturation/hue),
// audio & subtitle sync, and speed — all applied to the engine in real time,
// so adjustments don't need the menu. Mirrors PotPlayer's Control Panel.
class ControlPanel : public QDockWidget {
    Q_OBJECT
public:
    ControlPanel(MpvWidget* mpv, PlayerController* player, QWidget* parent = nullptr);

    void refresh();   // pull current values from the engine

private:
    QSlider* addRow(QFormLayout* f, const QString& label, int min, int max,
                    QLabel** valueOut);

    MpvWidget* m_mpv;
    PlayerController* m_player;
    QSlider* m_brightness;
    QSlider* m_contrast;
    QSlider* m_saturation;
    QSlider* m_hue;
    QSlider* m_audioSync;   // in 1/10 s units
    QSlider* m_subSync;     // in 1/10 s units
    QSlider* m_speed;       // in % (25..400)
    QLabel* m_brightnessV;
    QLabel* m_contrastV;
    QLabel* m_saturationV;
    QLabel* m_hueV;
    QLabel* m_audioSyncV;
    QLabel* m_subSyncV;
    QLabel* m_speedV;
};

} // namespace kp
