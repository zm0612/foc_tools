// StepAnalyzer.h -- 阶跃响应分析: 上升时间 / 超调 / 调节时间 / 稳态误差
#pragma once

#include <QVector>
#include <QPointF>

struct StepMetrics {
    double riseTime = 0;     // 10%->90% (s)
    double overshoot = 0;    // %
    double settlingTime = 0; // 进入 ±2% 带并保持 (s)
    double steadyError = 0;  // 终值 - 目标
    double finalValue = 0;
    bool   valid = false;
};

class StepAnalyzer
{
public:
    void begin(double startValue, double targetValue, double t0);
    void add(double t, double value);     // t 为绝对时间(s)
    bool active() const { return m_active; }
    void stop() { m_active = false; }
    int  sampleCount() const { return m_samples.size(); }
    double elapsed(double tNow) const { return tNow - m_t0; }

    StepMetrics compute() const;

private:
    bool   m_active = false;
    double m_start = 0, m_target = 0, m_t0 = 0;
    QVector<QPointF> m_samples;   // (t-t0, value)
};
