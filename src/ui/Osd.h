// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QWidget>
#include <QString>

class QTimer;

namespace kp {

// Lightweight on-screen message overlay (volume %, seek deltas, HW-decode info).
// Transparent to mouse; auto-hides. Lives on top of the video surface.
class Osd : public QWidget {
    Q_OBJECT
public:
    explicit Osd(QWidget* parent = nullptr);

public slots:
    void showMessage(const QString& text, int milliseconds = 1200);
    void hideNow();

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QString m_text;
    QTimer* m_timer;
};

} // namespace kp
