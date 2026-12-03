// MetricGaugeWidget.cpp
#include "widgets/MetricGaugeWidget.h"
#include "widgets/GaugeWidget.h"

#include <QComboBox>
#include <QFont>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QStylePainter>
#include <QStyleOptionComboBox>

namespace {

struct MetricDef {
    int id;
    const char *label;
    const char *unit;
    int decimals;
};

// 可选指标表 (顺序即下拉框顺序)
const MetricDef kMetrics[] = {
    {0, "Iq",        "A",   2},
    {1, "Id",        "A",   2},
    {2, "目标 Iq",    "A",   2},
    {3, "速度目标",   "rpm", 0},
    {4, "目标角度",   "°",   1},
    {5, "电角",      "°",   1},
    {6, "母线电压",   "V",   1},
    {7, "母线电流",   "A",   2},
    {8, "遥测频率",   "Hz",  0},
    {9, "Uq",        "V",   1},
    {10, "Ud",       "V",   1},
};

// 文本居中的下拉框 (Qt 非编辑状态下显示文字固定左对齐, 这里重绘使其居中)
class CenteredComboBox : public QComboBox
{
public:
    using QComboBox::QComboBox;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QStylePainter p(this);
        QStyleOptionComboBox opt;
        initStyleOption(&opt);
        p.drawComplexControl(QStyle::CC_ComboBox, opt);

        // 文字区域 = 从左边到箭头左侧, 居中绘制当前文本
        const QRect arrow = style()->subControlRect(QStyle::CC_ComboBox, &opt,
                                                    QStyle::SC_ComboBoxArrow, this);
        QRect tr = opt.rect;
        if (!arrow.isEmpty()) tr.setRight(arrow.left());
        tr.adjust(5, 1, -3, -1);

        p.setPen(palette().color(QPalette::WindowText));
        p.drawText(tr, Qt::AlignCenter,
                   fontMetrics().elidedText(currentText(), Qt::ElideRight, tr.width()));
    }
};

} // namespace

MetricGaugeWidget::MetricGaugeWidget(QWidget *parent) : QWidget(parent)
{
    m_combo = new CenteredComboBox;
    for (const MetricDef &m : kMetrics)
        m_combo->addItem(QString::fromUtf8(m.label), m.id);

    // 紧凑下拉框: 宽度正好容纳文字, 字号略小
    m_combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    QFont cf = m_combo->font();
    cf.setPointSizeF(qMax(7.0, cf.pointSizeF() - 1.0));
    m_combo->setFont(cf);

    m_gauge = new GaugeWidget(QStringLiteral("—"), QStringLiteral("—"), -10, 10);

    // 仪表在上, 下拉框紧贴其正下方并居中
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addWidget(m_gauge, 1);
    auto *row = new QHBoxLayout;
    row->addStretch();
    row->addWidget(m_combo);
    row->addStretch();
    root->addLayout(row);

    connect(m_combo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { refresh(); });

    // 初始默认: 第 1 个指标 (Iq)
    m_combo->setCurrentIndex(0);
}

void MetricGaugeWidget::selectMetric(int id)
{
    int idx = m_combo->findData(id);
    if (idx >= 0) m_combo->setCurrentIndex(idx);
}

void MetricGaugeWidget::updateTelemetry(const fl_telemetry_t &t, const fl_params_t &p,
                                        double telemetryRate)
{
    m_telemetry = t;
    m_params = p;
    m_rate = telemetryRate;
    m_hasParams = true;
    refresh();
}

void MetricGaugeWidget::refresh()
{
    const int id = m_combo->currentData().toInt();
    const MetricDef &def = kMetrics[id];

    double value = 0, lo = -10, hi = 10;
    const double curLimit = m_hasParams && m_params.pid[FL_LOOP_CURRENT].out_limit > 0.1
                                ? m_params.pid[FL_LOOP_CURRENT].out_limit : 12.0;
    const double rpmLimit = m_hasParams && m_params.velocity_limit > 1
                                ? foc::radsToRpm(m_params.velocity_limit) : 1900.0;
    const double vbusNom = m_hasParams && m_params.v_bus_nominal > 1
                               ? m_params.v_bus_nominal : 24.0;
    const double voltLim = qMax(40.0, vbusNom * 1.3);   // Uq/Ud 可正可负, 按母线电压定量程

    switch (id) {
    case 0: value = m_telemetry.iq;     lo = -curLimit;  hi = curLimit;  break;
    case 1: value = m_telemetry.id;     lo = -curLimit;  hi = curLimit;  break;
    case 2: value = m_telemetry.target; lo = -curLimit;  hi = curLimit;  break;
    case 3: value = foc::radsToRpm(m_telemetry.target); lo = -rpmLimit; hi = rpmLimit; break;
    case 4: value = foc::radToDeg(m_telemetry.target);  lo = -360.0;    hi = 360.0;    break;
    case 5: {
        double a = foc::radToDeg(m_telemetry.angle_el);
        a = std::fmod(a, 360.0); if (a < 0) a += 360.0;
        value = a; lo = 0.0; hi = 360.0; break;
    }
    case 6: value = m_telemetry.v_bus; lo = 0.0; hi = voltLim; break;
    case 7: value = m_telemetry.i_bus; lo = 0.0; hi = qMax(20.0, curLimit * 2.0); break;
    case 8: value = m_rate;           lo = 0.0; hi = 1000.0; break;
    case 9:  value = m_telemetry.uq;  lo = -voltLim; hi = voltLim; break;
    case 10: value = m_telemetry.ud;  lo = -voltLim; hi = voltLim; break;
    default: return;
    }

    m_gauge->setTitle(QString::fromUtf8(def.label));
    m_gauge->setUnit(QString::fromUtf8(def.unit));
    m_gauge->setDecimals(def.decimals);
    m_gauge->setRange(lo, hi);
    m_gauge->setValue(value);
}