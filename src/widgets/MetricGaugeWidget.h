// MetricGaugeWidget.h -- 下拉框 + 仪表: 可选择要显示的可选指标 (Iq/目标/电角/母线/遥测频率等)
#pragma once

#include <QWidget>
#include "core/Types.h"

class QComboBox;
class GaugeWidget;

class MetricGaugeWidget : public QWidget
{
    Q_OBJECT
public:
    explicit MetricGaugeWidget(QWidget *parent = nullptr);

    // 选择要显示的指标 (id 见 MetricGaugeWidget.cpp 的 kMetrics)
    void selectMetric(int id);

    // 用最新遥测/参数/遥测频率刷新当前选中的指标
    void updateTelemetry(const fl_telemetry_t &t, const fl_params_t &p, double telemetryRate);

private:
    void refresh();   // 依据当前选中项计算量程/数值并刷新仪表

    QComboBox   *m_combo = nullptr;
    GaugeWidget *m_gauge = nullptr;

    fl_telemetry_t m_telemetry{};
    fl_params_t    m_params{};
    double m_rate = 0.0;
    bool m_hasParams = false;
};