// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ControlPanel.h"
#include "engine/MpvWidget.h"
#include "engine/PlayerController.h"

#include <QFormLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSlider>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QWidget>

namespace kp {

ControlPanel::ControlPanel(MpvWidget* mpv, PlayerController* player, QWidget* parent)
    : QDockWidget(tr("Control Panel"), parent), m_mpv(mpv), m_player(player) {
    setObjectName(QStringLiteral("ControlPanel"));
    setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable |
                QDockWidget::DockWidgetFloatable);

    auto* root = new QWidget(this);
    auto* outer = new QVBoxLayout(root);
    auto* f = new QFormLayout();
    f->setLabelAlignment(Qt::AlignLeft);

    m_brightness = addRow(f, tr("Brightness"), -100, 100, &m_brightnessV);
    m_contrast   = addRow(f, tr("Contrast"), -100, 100, &m_contrastV);
    m_saturation = addRow(f, tr("Saturation"), -100, 100, &m_saturationV);
    m_hue        = addRow(f, tr("Hue"), -100, 100, &m_hueV);
    m_audioSync  = addRow(f, tr("Audio sync"), -50, 50, &m_audioSyncV);   // ±5.0s
    m_subSync    = addRow(f, tr("Subtitle sync"), -50, 50, &m_subSyncV);
    m_speed      = addRow(f, tr("Speed"), 25, 400, &m_speedV);           // 0.25..4.0×

    outer->addLayout(f);
    auto* reset = new QPushButton(tr("Reset all"), root);
    connect(reset, &QPushButton::clicked, this, [this] {
        m_brightness->setValue(0); m_contrast->setValue(0);
        m_saturation->setValue(0); m_hue->setValue(0);
        m_audioSync->setValue(0); m_subSync->setValue(0);
        m_speed->setValue(100);
    });
    outer->addWidget(reset);
    outer->addStretch(1);

    // --- live wiring ---
    auto bindColor = [this](QSlider* s, const QString& prop, QLabel* v) {
        connect(s, &QSlider::valueChanged, this, [this, prop, v](int val) {
            m_mpv->setProperty(prop, val);
            v->setText(QString::number(val));
        });
    };
    bindColor(m_brightness, QStringLiteral("brightness"), m_brightnessV);
    bindColor(m_contrast, QStringLiteral("contrast"), m_contrastV);
    bindColor(m_saturation, QStringLiteral("saturation"), m_saturationV);
    bindColor(m_hue, QStringLiteral("hue"), m_hueV);

    connect(m_audioSync, &QSlider::valueChanged, this, [this](int v) {
        m_mpv->setProperty(QStringLiteral("audio-delay"), v / 10.0);
        m_audioSyncV->setText(QStringLiteral("%1 s").arg(v / 10.0, 0, 'f', 1));
    });
    connect(m_subSync, &QSlider::valueChanged, this, [this](int v) {
        m_mpv->setProperty(QStringLiteral("sub-delay"), v / 10.0);
        m_subSyncV->setText(QStringLiteral("%1 s").arg(v / 10.0, 0, 'f', 1));
    });
    connect(m_speed, &QSlider::valueChanged, this, [this](int v) {
        m_player->setSpeed(v / 100.0);
        m_speedV->setText(QStringLiteral("%1×").arg(v / 100.0, 0, 'f', 2));
    });

    setWidget(root);
    refresh();
}

QSlider* ControlPanel::addRow(QFormLayout* f, const QString& label,
                              int min, int max, QLabel** valueOut) {
    auto* row = new QWidget(this);
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    auto* s = new QSlider(Qt::Horizontal, row);
    s->setRange(min, max);
    auto* v = new QLabel(QStringLiteral("0"), row);
    v->setMinimumWidth(44);
    v->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    h->addWidget(s, 1);
    h->addWidget(v);
    f->addRow(label, row);
    *valueOut = v;
    return s;
}

void ControlPanel::refresh() {
    const QSignalBlocker b1(m_brightness), b2(m_contrast), b3(m_saturation),
        b4(m_hue), b5(m_audioSync), b6(m_subSync), b7(m_speed);
    m_brightness->setValue(static_cast<int>(m_mpv->propertyDouble(QStringLiteral("brightness"))));
    m_contrast->setValue(static_cast<int>(m_mpv->propertyDouble(QStringLiteral("contrast"))));
    m_saturation->setValue(static_cast<int>(m_mpv->propertyDouble(QStringLiteral("saturation"))));
    m_hue->setValue(static_cast<int>(m_mpv->propertyDouble(QStringLiteral("hue"))));
    m_audioSync->setValue(static_cast<int>(m_mpv->propertyDouble(QStringLiteral("audio-delay")) * 10));
    m_subSync->setValue(static_cast<int>(m_mpv->propertyDouble(QStringLiteral("sub-delay")) * 10));
    m_speed->setValue(static_cast<int>(m_player->speed() * 100));
    m_brightnessV->setText(QString::number(m_brightness->value()));
    m_contrastV->setText(QString::number(m_contrast->value()));
    m_saturationV->setText(QString::number(m_saturation->value()));
    m_hueV->setText(QString::number(m_hue->value()));
    m_audioSyncV->setText(QStringLiteral("%1 s").arg(m_audioSync->value() / 10.0, 0, 'f', 1));
    m_subSyncV->setText(QStringLiteral("%1 s").arg(m_subSync->value() / 10.0, 0, 'f', 1));
    m_speedV->setText(QStringLiteral("%1×").arg(m_speed->value() / 100.0, 0, 'f', 2));
}

} // namespace kp
