// GaugeWidget.cpp
#include "widgets/GaugeWidget.h"
#include "app/Theme.h"

#include <QPainter>
#include <QFontMetrics>
#include <QtMath>
#include <cmath>

GaugeWidget::GaugeWidget(const QString &title, const QString &unit,
                         double min, double max, QWidget *parent)
    : QWidget(parent), m_title(title), m_unit(unit), m_min(min), m_max(max)
{
}

void GaugeWidget::setRange(double min, double max) { m_min = min; m_max = max; update(); }
void GaugeWidget::setValue(double v)  { m_value = v; update(); }
void GaugeWidget::setTarget(double v) { m_target = v; m_hasTarget = !qIsNaN(v); update(); }
void GaugeWidget::setWarnAbove(double v) { m_warn = v; m_hasWarn = !qIsNaN(v); update(); }

// 值 -> 角度(度, Qt 约定 0°=右, 顺时针为负; 量程 225°..-45° 顺时针 270°)
static double valueToDeg(double v, double lo, double hi)
{
    double f = (hi > lo) ? (v - lo) / (hi - lo) : 0.0;
    f = qBound(0.0, f, 1.0);
    return 225.0 - f * 270.0;
}

// 选出"美观"的刻度步长 (1/2/5 × 10^n), 目标约 5~6 段
static double niceStep(double span)
{
    if (span <= 0) return 1.0;
    const double raw = span / 6.0;
    const double mag = std::pow(10.0, std::floor(std::log10(raw)));
    const double norm = raw / mag;
    double s = 1.0;
    if (norm >= 7.5)      s = 10.0;
    else if (norm >= 3.5) s = 5.0;
    else if (norm >= 1.5) s = 2.0;
    return s * mag;
}

// 主刻度步长 (全圆量程按 90° 划分, 更符合角度习惯)
static double tickStep(double lo, double hi)
{
    if (hi <= lo) return 1.0;
    if (std::abs((hi - lo) - 360.0) < 1.0) return 90.0;
    return niceStep(hi - lo);
}

// 刻度数值需要的小数位 (由步长决定)
static int stepDecimals(double step)
{
    if (step >= 1.0) return 0;
    return (int)std::ceil(-std::log10(step) - 1e-9);
}

static QString formatTick(double v, int dec)
{
    if (std::abs(v) < 1e-12) v = 0.0;   // 消除 -0.0 等浮点尾巴
    return QString::number(v, 'f', dec);
}

void GaugeWidget::paintEvent(QPaintEvent *)
{
    QPainter pr(this);
    pr.setRenderHint(QPainter::Antialiasing, true);

    // ---- 字体 ----
    QFont base = font();
    QFont titleFont = base; titleFont.setBold(true);
    QFont unitFont  = base; unitFont.setPointSizeF(qMax(6.0, base.pointSizeF() * 0.78));
    QFont tickFont  = base; tickFont.setPointSizeF(qMax(6.0, base.pointSizeF() * 0.74));
    QFontMetricsF tfm(base), ufm(unitFont), lfm(tickFont);

    // ---- 几何: 圆盘尽量占满(两侧留更多余量, 避免右侧刻度/文字被裁), 单位在右上角, 标题在指针下方缺口 ----
    const double side = qMax(20.0, qMin(double(width()) - 16.0, double(height()) - 10.0));
    const double cx = width() / 2.0;
    const double cy = side / 2.0 + 4.0;
    const double r = side / 2.0 - 8.0;
    const QRectF arcRect(cx - r, cy - r, 2 * r, 2 * r);
    const double pw = qBound(6.0, r * 0.16, 10.0);   // 弧线宽随尺寸缩放

    // ---- 背景弧 ----
    pr.setPen(QPen(theme::bg2, pw, Qt::SolidLine, Qt::RoundCap));
    pr.drawArc(arcRect, int(225 * 16), int(-270 * 16));

    // ---- 告警区 ----
    if (m_hasWarn) {
        double wf = qBound(0.0, (m_warn - m_min) / (m_max - m_min), 1.0);
        pr.setPen(QPen(theme::red, pw, Qt::SolidLine, Qt::RoundCap));
        pr.drawArc(arcRect, int((225 - wf * 270) * 16), int(-(1 - wf) * 270 * 16));
    }

    // ---- 数值填充弧 ----
    const bool warnOn = m_hasWarn && m_value >= m_warn;
    const QColor fillCol = warnOn ? theme::red : theme::cyan;
    const double f = qBound(0.0, (m_value - m_min) / (m_max - m_min), 1.0);
    pr.setPen(QPen(fillCol, pw, Qt::SolidLine, Qt::RoundCap));
    pr.drawArc(arcRect, int(225 * 16), int(-f * 270 * 16));

    // ---- 刻度 ----
    const double step = tickStep(m_min, m_max);
    const double minorStep = step / 5.0;
    const int dec = stepDecimals(step);

    auto tickPoint = [&](double angDeg, double radius) {
        const double rad = qDegreesToRadians(angDeg);
        return QPointF(cx + radius * qCos(rad), cy - radius * qSin(rad));
    };

    // 次刻度 (无数字, 细线)
    {
        const int j0 = (int)std::ceil(m_min / minorStep - 1e-9);
        const int j1 = (int)std::floor(m_max / minorStep + 1e-9);
        pr.setPen(QPen(theme::grid, 1));
        for (int j = j0; j <= j1; ++j) {
            if (j % 5 == 0) continue;   // 主刻度位置跳过
            const double val = j * minorStep;
            const double frac = (val - m_min) / (m_max - m_min);
            const double deg = 225.0 - frac * 270.0;
            pr.drawLine(tickPoint(deg, r - pw - 2), tickPoint(deg, r - pw + 3));
        }
    }

    // 主刻度 (带数值)
    pr.setFont(tickFont);
    {
        const int i0 = (int)std::ceil(m_min / step - 1e-9);
        const int i1 = (int)std::floor(m_max / step + 1e-9);
        const double labelR = r - pw - 12;
        for (int i = i0; i <= i1; ++i) {
            const double val = i * step;
            const double frac = (val - m_min) / (m_max - m_min);
            const double deg = 225.0 - frac * 270.0;
            // 主刻度线
            pr.setPen(QPen(theme::grid, 1.5));
            pr.drawLine(tickPoint(deg, r - pw - 6), tickPoint(deg, r - 2));
            // 数值 (刻度内侧): 按实际字宽放置并夹在控件内, 避免右侧被裁
            const QString txt = formatTick(val, dec);
            const double tw = lfm.horizontalAdvance(txt);
            QPointF lc = tickPoint(deg, labelR);
            lc.setX(qBound(tw / 2 + 2.0, lc.x(), double(width()) - tw / 2 - 2.0));
            pr.setPen(theme::muted);
            pr.drawText(QRectF(lc.x() - tw / 2, lc.y() - (lfm.height() + 2) / 2,
                               tw, lfm.height() + 2),
                        Qt::AlignCenter, txt);
        }
    }

    // ---- 目标标记 ----
    if (m_hasTarget) {
        double deg = valueToDeg(m_target, m_min, m_max);
        pr.setPen(QPen(theme::amber, 2.5));
        pr.drawLine(tickPoint(deg, r - pw - 2), tickPoint(deg, r + 2));
    }

    // ---- 指针 ----
    {
        double deg = valueToDeg(m_value, m_min, m_max);
        double rad = qDegreesToRadians(deg);
        QPointF tip(cx + (r - 12) * qCos(rad), cy - (r - 12) * qSin(rad));
        QPointF tail(cx - 12 * qCos(rad), cy + 12 * qSin(rad));
        pr.setPen(QPen(fillCol, 3, Qt::SolidLine, Qt::RoundCap));
        pr.drawLine(tail, tip);
        pr.setBrush(theme::fg);
        pr.setPen(Qt::NoPen);
        pr.drawEllipse(QPointF(cx, cy), 5, 5);
    }

    // ---- 单位 (圆盘右上角外侧, 靠近表盘但不压住圆弧) ----
    pr.setFont(unitFont);
    pr.setPen(theme::muted);
    {
        const double uw = ufm.horizontalAdvance(m_unit);
        const QPointF upos = tickPoint(45.0, r + 16);
        pr.drawText(QRectF(upos.x() - uw / 2, upos.y() - (ufm.height() + 2) / 2,
                           uw, ufm.height() + 2),
                    Qt::AlignCenter, m_unit);
    }

    // ---- 标题 (指针中心下方缺口, 单行居中) ----
    pr.setFont(titleFont);
    pr.setPen(theme::fg);
    const double titleY = cy + r * 0.70;
    pr.drawText(QRectF(0, titleY - (tfm.height() + 2) / 2.0, width(), tfm.height() + 2),
                Qt::AlignHCenter | Qt::AlignVCenter, m_title);
}