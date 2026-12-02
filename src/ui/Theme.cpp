// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/Theme.h"

#include <QApplication>
#include <QStyleFactory>
#include <QPalette>
#include <QColor>

namespace kp {

// PotPlayer's palette: charcoal chrome (#1e1e1e), dark panels, light-grey text,
// and a yellow accent (#fae100) for progress, hover and checked states.
void applyDarkTheme(QApplication& app) {
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    const QColor accent(0xfa, 0xe1, 0x00);
    const QColor chrome(0x1e, 0x1e, 0x1e);
    const QColor panel(0x26, 0x26, 0x26);
    const QColor text(0xd8, 0xd8, 0xd8);
    const QColor dim(0x86, 0x86, 0x86);

    QPalette p;
    p.setColor(QPalette::Window, chrome);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, QColor(0x18, 0x18, 0x18));
    p.setColor(QPalette::AlternateBase, QColor(0x22, 0x22, 0x22));
    p.setColor(QPalette::ToolTipBase, QColor(0x2a, 0x2a, 0x2a));
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, panel);
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::Highlight, accent);
    p.setColor(QPalette::HighlightedText, chrome);
    p.setColor(QPalette::Link, accent);
    p.setColor(QPalette::PlaceholderText, dim);
    p.setColor(QPalette::Disabled, QPalette::Text, dim);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, dim);
    p.setColor(QPalette::Disabled, QPalette::WindowText, dim);
    app.setPalette(p);

    app.setStyleSheet(QStringLiteral(R"QSS(
        * { outline: none; }
        QToolTip { color: #e8e8e8; background: #2a2a2a; border: 1px solid #3c3c3c;
                   padding: 3px 6px; }
        QMenu { background: #232323; border: 1px solid #3a3a3a; padding: 3px 0; }
        QMenu::item { padding: 5px 30px 5px 26px; color: #d8d8d8; }
        QMenu::item:selected { background: #3a3a3a; color: #fae100; }
        QMenu::item:disabled { color: #5a5a5a; }
        QMenu::separator { height: 1px; background: #383838; margin: 3px 8px; }
        QMenu::indicator:checked { background: #fae100; border-radius: 2px;
                                   width: 8px; height: 8px; margin-left: 8px; }
        QDockWidget { color: #c8c8c8; }
        QDockWidget::title { background: #1e1e1e; padding: 6px 8px;
                             border-bottom: 1px solid #111111; }
        QListWidget, QTableWidget { background: #181818; border: none; }
        QListWidget::item { padding: 4px 6px; color: #c8c8c8; }
        QListWidget::item:hover { background: #262626; }
        QListWidget::item:selected, QTableWidget::item:selected {
            background: #3a3a3a; color: #fae100; }
        QHeaderView::section { background: #232323; color: #a8a8a8; border: none;
                               border-bottom: 1px solid #111; padding: 5px; }
        QTabBar::tab { background: transparent; color: #868686; padding: 7px 14px; }
        QTabBar::tab:selected { color: #fae100; border-bottom: 2px solid #fae100; }
        QTabWidget::pane { border: 1px solid #333; top: -1px; }
        QPushButton { background: #2c2c2c; color: #d8d8d8; border: 1px solid #3a3a3a;
                      padding: 5px 14px; border-radius: 2px; }
        QPushButton:hover { background: #363636; border-color: #4a4a4a; }
        QPushButton:pressed { background: #1a1a1a; }
        QPushButton:default { border-color: #fae100; }
        QPushButton:disabled { background: #242424; color: #5a5a5a; border-color: #2e2e2e; }
        QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QKeySequenceEdit {
            background: #141414; color: #d8d8d8; border: 1px solid #3a3a3a;
            padding: 4px 6px; border-radius: 2px; }
        QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus {
            border-color: #fae100; }
        QComboBox::drop-down { border: none; }
        QCheckBox { color: #d8d8d8; }
        QCheckBox::indicator { width: 14px; height: 14px; border: 1px solid #4a4a4a;
                               background: #141414; }
        QCheckBox::indicator:checked { background: #fae100; border-color: #fae100; }
        QSlider::groove:horizontal { height: 4px; background: #000000;
                                     border: 1px solid #303030; }
        QSlider::sub-page:horizontal { background: #fae100; }
        QSlider::handle:horizontal { width: 11px; margin: -5px 0; border-radius: 5px;
                                     background: #f0f0f0; }
        QSlider::handle:horizontal:hover { background: #fae100; }
        QScrollBar:vertical { background: #1a1a1a; width: 10px; margin: 0; }
        QScrollBar::handle:vertical { background: #3a3a3a; min-height: 24px; }
        QScrollBar::handle:vertical:hover { background: #4a4a4a; }
        QScrollBar:horizontal { background: #1a1a1a; height: 10px; margin: 0; }
        QScrollBar::handle:horizontal { background: #3a3a3a; min-width: 24px; }
        QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }
    )QSS"));
}

} // namespace kp
