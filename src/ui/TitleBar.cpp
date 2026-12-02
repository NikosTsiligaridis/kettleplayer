// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/TitleBar.h"
#include "ui/GlyphButton.h"
#include "ui/Glyphs.h"

#include <QAbstractButton>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QMouseEvent>
#include <QWindow>
#include <QFontMetrics>

namespace kp {

// "KettlePlayer ˅" — opens the full main menu (PotPlayer's logo button).
class AppMenuButton : public QAbstractButton {
public:
    explicit AppMenuButton(QWidget* parent) : QAbstractButton(parent) {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover, true);
        QFont f = font(); f.setBold(true); f.setPixelSize(13); setFont(f);
    }
    QSize sizeHint() const override {
        return {QFontMetrics(font()).horizontalAdvance(label()) + 34, 31};
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const bool hot = underMouse() || isDown();
        if (hot) p.fillRect(rect(), palette::tileHover);
        const QColor c = hot ? palette::accent : palette::text;
        p.setPen(c);
        p.setFont(font());
        const int textW = QFontMetrics(font()).horizontalAdvance(label());
        p.drawText(QRect(10, 0, textW + 2, height()), Qt::AlignVCenter | Qt::AlignLeft, label());
        paintGlyph(p, Glyph::Menu, QRectF(14 + textW, height() / 2.0 - 4.5, 9, 9), c);
    }
    void enterEvent(QEnterEvent*) override { update(); }
    void leaveEvent(QEvent*) override { update(); }
private:
    static QString label() { return QStringLiteral("KettlePlayer"); }
};

TitleBar::TitleBar(QWidget* parent) : QWidget(parent) {
    setFixedHeight(31);
    setAutoFillBackground(false);

    m_menu = new AppMenuButton(this);
    connect(m_menu, &QAbstractButton::clicked, this, [this] {
        emit menuRequested(m_menu->mapToGlobal(QPoint(0, m_menu->height())));
    });

    m_type = new QLabel(this);
    m_type->setStyleSheet(QStringLiteral(
        "QLabel { color:#c8c8c8; border:1px solid #4a4a4a; border-radius:3px;"
        " padding:0px 4px; font-size:10px; font-weight:bold; }"));
    m_type->setFixedHeight(16);
    m_type->setAlignment(Qt::AlignCenter);
    m_type->hide();

    m_title = new QLabel(this);
    m_title->setStyleSheet(QStringLiteral("QLabel { color:#c8c8c8; font-size:12px; }"));
    m_title->setAttribute(Qt::WA_TransparentForMouseEvents);   // drag through it
    m_title->setMinimumWidth(10);

    auto mk = [this](Glyph g, const QString& tip) {
        auto* b = new GlyphButton(g, GlyphButton::Style::Glyph, this);
        b->setGlyphSize(11);
        b->setFixedSize(26, 31);
        b->setToolTip(tip);
        return b;
    };
    m_pin = mk(Glyph::Pin, tr("Stay on top"));
    m_pin->setCheckable(true);
    m_pin->setCheckedGlyph(Glyph::PinActive);
    m_min = mk(Glyph::Minimize, tr("Minimize"));
    m_max = mk(Glyph::Maximize, tr("Maximize"));
    m_full = mk(Glyph::Fullscreen, tr("Fullscreen (Enter)"));
    m_close = mk(Glyph::Close, tr("Close"));

    connect(m_pin, &QAbstractButton::toggled, this, &TitleBar::pinToggled);
    connect(m_min, &QAbstractButton::clicked, this, &TitleBar::minimizeRequested);
    connect(m_max, &QAbstractButton::clicked, this, &TitleBar::maximizeToggleRequested);
    connect(m_full, &QAbstractButton::clicked, this, &TitleBar::fullscreenRequested);
    connect(m_close, &QAbstractButton::clicked, this, &TitleBar::closeRequested);

    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(0, 0, 4, 0);
    lay->setSpacing(0);
    lay->addWidget(m_menu);
    lay->addSpacing(6);
    lay->addWidget(m_type, 0, Qt::AlignVCenter);
    lay->addSpacing(8);
    lay->addWidget(m_title, 1);
    for (auto* b : {m_pin, m_min, m_max, m_full, m_close})
        lay->addWidget(b);
}

void TitleBar::setTitle(const QString& t) {
    m_fullTitle = t;
    updateTitleElide();
}

void TitleBar::setFileType(const QString& type) {
    m_type->setText(type.toUpper());
    m_type->setVisible(!type.isEmpty());
}

void TitleBar::setMaximized(bool maximized) {
    m_max->setGlyph(maximized ? Glyph::Restore : Glyph::Maximize);
    m_max->setToolTip(maximized ? tr("Restore") : tr("Maximize"));
}

void TitleBar::togglePin() { m_pin->toggle(); }

void TitleBar::setPinned(bool pinned) {
    const QSignalBlocker b(m_pin);
    m_pin->setChecked(pinned);
}

void TitleBar::updateTitleElide() {
    const QFontMetrics fm(m_title->font());
    m_title->setText(fm.elidedText(m_fullTitle, Qt::ElideMiddle, std::max(10, m_title->width())));
    m_title->setToolTip(m_fullTitle);
}

void TitleBar::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    updateTitleElide();
}

void TitleBar::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), palette::chrome);
    p.fillRect(QRect(0, height() - 1, width(), 1), palette::chromeEdge);
}

void TitleBar::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton && window()->windowHandle()) {
        window()->windowHandle()->startSystemMove();   // works on Wayland & X11
        e->accept();
        return;
    }
    QWidget::mousePressEvent(e);
}

void TitleBar::mouseDoubleClickEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton) {
        emit maximizeToggleRequested();
        e->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(e);
}

} // namespace kp
