// Theme.cpp
#include "app/Theme.h"
#include <QApplication>
#include <QPalette>
#include <QFont>
#include <QProxyStyle>
#include <QStyleOption>
#include <QPainter>

namespace {

// 让 QComboBox / QSpinBox 的箭头指示在深色背景上清晰可见。
// Fusion 默认用偏灰的箭头色, 在深色输入框上几乎看不清。
class NeonStyle : public QProxyStyle
{
public:
    using QProxyStyle::QProxyStyle;

    void drawPrimitive(PrimitiveElement elem, const QStyleOption *option,
                       QPainter *painter, const QWidget *widget) const override
    {
        switch (elem) {
        case PE_IndicatorArrowUp:
        case PE_IndicatorSpinUp:
            drawTriangle(painter, option, Qt::UpArrow); return;
        case PE_IndicatorArrowDown:
        case PE_IndicatorSpinDown:
            drawTriangle(painter, option, Qt::DownArrow); return;
        case PE_IndicatorArrowLeft:
            drawTriangle(painter, option, Qt::LeftArrow); return;
        case PE_IndicatorArrowRight:
            drawTriangle(painter, option, Qt::RightArrow); return;
        default:
            break;
        }
        QProxyStyle::drawPrimitive(elem, option, painter, widget);
    }

private:
    void drawTriangle(QPainter *p, const QStyleOption *opt, Qt::ArrowType type) const
    {
        const QRectF r = opt->rect;
        QPolygonF tri;
        switch (type) {
        case Qt::UpArrow:
            tri << QPointF(r.left() + r.width() * 0.25, r.top() + r.height() * 0.68)
                << QPointF(r.left() + r.width() * 0.50, r.top() + r.height() * 0.32)
                << QPointF(r.left() + r.width() * 0.75, r.top() + r.height() * 0.68);
            break;
        case Qt::DownArrow:
            tri << QPointF(r.left() + r.width() * 0.25, r.top() + r.height() * 0.32)
                << QPointF(r.left() + r.width() * 0.50, r.top() + r.height() * 0.68)
                << QPointF(r.left() + r.width() * 0.75, r.top() + r.height() * 0.32);
            break;
        case Qt::LeftArrow:
            tri << QPointF(r.left() + r.width() * 0.62, r.top() + r.height() * 0.25)
                << QPointF(r.left() + r.width() * 0.32, r.top() + r.height() * 0.50)
                << QPointF(r.left() + r.width() * 0.62, r.top() + r.height() * 0.75);
            break;
        case Qt::RightArrow:
            tri << QPointF(r.left() + r.width() * 0.32, r.top() + r.height() * 0.25)
                << QPointF(r.left() + r.width() * 0.62, r.top() + r.height() * 0.50)
                << QPointF(r.left() + r.width() * 0.32, r.top() + r.height() * 0.75);
            break;
        default:
            return;
        }
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        p->setPen(Qt::NoPen);
        p->setBrush(QColor(0xb8, 0xc2, 0xd4));   // 浅蓝灰, 深底上清晰
        p->drawPolygon(tri);
        p->restore();
    }
};

} // namespace

namespace theme {

void apply(QApplication *app)
{
    // 关键: 设置一个同时覆盖拉丁与 CJK 的默认字体, 使字形度量与渲染一致。
    // 否则中文走 CJK 回退字体(行高更大), 而布局按拉丁字体度量, 会导致文字下半被裁切。
    QFont base = app->font();
    base.setFamilies({
        QStringLiteral("Noto Sans CJK SC"),
        QStringLiteral("Noto Sans CJK JP"),
        QStringLiteral("WenQuanYi Micro Hei"),
        QStringLiteral("Droid Sans Fallback"),
        QStringLiteral("DejaVu Sans"),
    });
    app->setFont(base);

    app->setStyle(new NeonStyle(QStringLiteral("Fusion")));

    QPalette p;
    p.setColor(QPalette::Window, bg0);
    p.setColor(QPalette::WindowText, fg);
    p.setColor(QPalette::Base, bg1);
    p.setColor(QPalette::AlternateBase, bg2);
    p.setColor(QPalette::Text, fg);
    p.setColor(QPalette::Button, bg2);
    p.setColor(QPalette::ButtonText, fg);
    p.setColor(QPalette::ToolTipBase, bg2);
    p.setColor(QPalette::ToolTipText, fg);
    p.setColor(QPalette::Highlight, cyan);
    p.setColor(QPalette::HighlightedText, bg0);
    p.setColor(QPalette::PlaceholderText, muted);
    p.setColor(QPalette::Disabled, QPalette::Text, muted);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, muted);
    app->setPalette(p);

    const QString qss = QStringLiteral(R"(
* { outline: none; }
QWidget { color: #d6deee; font-size: 10.5pt; }
QMainWindow, QDialog { background: #0b0f17; }

QToolBar { background: #141a26; border: none; border-bottom: 1px solid #242e40; spacing: 6px; min-height: 40px; }
QStatusBar { background: #0b0f17; color: #8893a8; border-top: 1px solid #242e40; min-height: 28px; }
QStatusBar::item { border: none; }

QGroupBox {
    background: #141a26; border: 1px solid #242e40; border-radius: 8px;
    margin-top: 14px; padding: 8px;
}
QGroupBox::title {
    subcontrol-origin: margin; subcontrol-position: top left;
    left: 10px; padding: 0 6px; color: #22d3ee; font-weight: bold;
}

QLabel { background: transparent; }

QPushButton {
    background: #1d2534; border: 1px solid #2c3850; border-radius: 6px;
    padding: 6px 12px; color: #d6deee;
}
QPushButton:hover { background: #22304a; border-color: #22d3ee; color: #ffffff; }
QPushButton:pressed { background: #22304a; }
QPushButton:disabled { color: #5a6378; border-color: #222b3c; }
QPushButton:checked { background: #10364a; border-color: #22d3ee; color: #9fe9f5; }

QPushButton#connectButton { background: #123a2a; border-color: #2bd47a; color: #8ff0bd; font-weight: bold; }
QPushButton#connectButton:hover { background: #164a35; border-color: #3ff09a; }

QToolButton {
    background: #1d2534; border: 1px solid #2c3850; border-radius: 5px;
    padding: 3px 8px; color: #d6deee;
}
QToolButton:hover { border-color: #22d3ee; color: #ffffff; }

QMenuBar { background: #0b0f17; color: #d6deee; border-bottom: 1px solid #242e40; }
QMenuBar::item { background: transparent; padding: 5px 10px; }
QMenuBar::item:selected { background: #1d2534; color: #22d3ee; border-radius: 4px; }
QMenu { background: #141a26; border: 1px solid #2c3850; padding: 4px; }
QMenu::item { padding: 5px 22px; border-radius: 4px; }
QMenu::item:selected { background: #22304a; color: #ffffff; }
QMenu::separator { height: 1px; background: #242e40; margin: 4px 6px; }
QPushButton#estopButton {
    background: #3a1216; border: 2px solid #ef4757; color: #ff9aa5;
    font-weight: bold; padding: 10px; border-radius: 8px; font-size: 12pt;
}
QPushButton#estopButton:hover { background: #511a20; }

QComboBox, QLineEdit, QSpinBox, QDoubleSpinBox {
    background: #1d2534; border: 1px solid #2c3850; border-radius: 5px;
    padding: 4px 6px; selection-background-color: #22d3ee; selection-color: #0b0f17;
}
QComboBox:hover, QLineEdit:hover, QSpinBox:hover, QDoubleSpinBox:hover { border-color: #3a4a68; }
QComboBox:focus, QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus { border-color: #22d3ee; }
QComboBox::drop-down { border: none; border-left: 1px solid #2c3850; width: 20px; }
QComboBox::down-arrow { image: url(:/arrow-down.png); }
QSpinBox::up-button, QDoubleSpinBox::up-button,
QSpinBox::down-button, QDoubleSpinBox::down-button {
    background: #2c3850; border: none; width: 16px;
}
QSpinBox::up-button:hover, QDoubleSpinBox::up-button:hover,
QSpinBox::down-button:hover, QDoubleSpinBox::down-button:hover { background: #3a4a68; }
QSpinBox::up-arrow, QDoubleSpinBox::up-arrow { image: url(:/arrow-up.png); }
QSpinBox::down-arrow, QDoubleSpinBox::down-arrow { image: url(:/arrow-down.png); }
QComboBox QAbstractItemView {
    background: #1d2534; border: 1px solid #2c3850;
    selection-background-color: #22304a; color: #d6deee;
}

QPlainTextEdit, QTextEdit {
    background: #0d1220; border: 1px solid #242e40; border-radius: 6px;
    selection-background-color: #22d3ee; selection-color: #0b0f17;
}

QTabWidget::pane { border: 1px solid #242e40; border-radius: 6px; top: -1px; }
QTabBar::tab {
    background: #141a26; color: #8893a8; padding: 6px 14px;
    border: 1px solid #242e40; border-bottom: none;
    border-top-left-radius: 6px; border-top-right-radius: 6px;
}
QTabBar::tab:selected { background: #1d2534; color: #22d3ee; }
QTabBar::tab:hover { color: #d6deee; }

QDockWidget { titlebar-close-icon: none; color: #22d3ee; }
QDockWidget::title { background: #141a26; padding: 6px; border-bottom: 1px solid #242e40; }

QSlider::groove:horizontal { height: 6px; background: #1d2534; border-radius: 3px; }
QSlider::sub-page:horizontal { background: #22d3ee; border-radius: 3px; }
QSlider::handle:horizontal {
    width: 16px; margin: -6px 0; border-radius: 8px;
    background: #d6deee; border: 2px solid #22d3ee;
}
QSlider::handle:horizontal:hover { background: #ffffff; }

QCheckBox::indicator, QRadioButton::indicator { width: 16px; height: 16px; }
QCheckBox::indicator {
    border: 1px solid #2c3850; border-radius: 4px; background: #1d2534;
}
QCheckBox::indicator:checked { background: #22d3ee; border-color: #22d3ee; }

QScrollBar:vertical { background: #0d1220; width: 10px; margin: 0; }
QScrollBar::handle:vertical { background: #2c3850; border-radius: 5px; min-height: 24px; }
QScrollBar::handle:vertical:hover { background: #3a4a68; }
QScrollBar:horizontal { background: #0d1220; height: 10px; margin: 0; }
QScrollBar::handle:horizontal { background: #2c3850; border-radius: 5px; min-width: 24px; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }

QToolTip { background: #1d2534; color: #d6deee; border: 1px solid #22d3ee; }
)");

    app->setStyleSheet(qss);
}

} // namespace theme
