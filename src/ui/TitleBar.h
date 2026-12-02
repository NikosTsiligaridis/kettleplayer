// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QWidget>

class QLabel;

namespace kp {

class GlyphButton;
class AppMenuButton;

// PotPlayer-style custom title bar (31 px) for the frameless main window:
//   [KettlePlayer ˅] [MP4] title …          [pin] [–] [□] [⛶] [✕]
// Drag to move, double-click to maximize/restore.
class TitleBar : public QWidget {
    Q_OBJECT
public:
    explicit TitleBar(QWidget* parent = nullptr);

    void setTitle(const QString& title);
    void setFileType(const QString& type);   // e.g. "MP4"; empty hides the tag
    void setMaximized(bool maximized);
    void setPinned(bool pinned);
    void togglePin();                // like clicking the pin (emits pinToggled)

    QSize sizeHint() const override { return {600, 31}; }

signals:
    void menuRequested(const QPoint& globalPos);
    void pinToggled(bool on);
    void minimizeRequested();
    void maximizeToggleRequested();
    void fullscreenRequested();
    void closeRequested();

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void resizeEvent(QResizeEvent*) override;

private:
    void updateTitleElide();

    AppMenuButton* m_menu;
    QLabel* m_type;
    QLabel* m_title;
    QString m_fullTitle;
    GlyphButton* m_pin;
    GlyphButton* m_min;
    GlyphButton* m_max;
    GlyphButton* m_full;
    GlyphButton* m_close;
};

} // namespace kp
