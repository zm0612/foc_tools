// StepAnalyzer.cpp
#include "core/StepAnalyzer.h"
#include <cmath>
#include <algorithm>

void StepAnalyzer::begin(double startValue, double targetValue, double t0)
{
    m_start = startValue;
    m_target = targetValue;
    m_t0 = t0;
    m_samples.clear();
    m_active = true;
}

void StepAnalyzer::add(double t, double value)
{
    if (!m_active) return;
    m_samples.append(QPointF(t - m_t0, value));
}

StepMetrics StepAnalyzer::compute() const
{
    StepMetrics m;
    const double delta = m_target - m_start;
    if (m_samples.size() < 5 || std::fabs(delta) < 1e-9)
        return m;

    const int n = m_samples.size();
    const double dir = (delta > 0) ? 1.0 : -1.0;

    // 终值: 末尾 20% 样本均值
    const int k = std::max(1, n / 5);
    double finalV = 0;
    for (int i = n - k; i < n; ++i) finalV += m_samples[i].y();
    finalV /= k;

    // 峰值(沿阶跃方向)
    double peak = m_samples[0].y();
    for (const QPointF &s : m_samples)
        if (dir * s.y() > dir * peak) peak = s.y();
    double overshoot = dir * (peak - m_target) / std::fabs(delta) * 100.0;
    if (overshoot < 0) overshoot = 0;

    // 上升时间 10%->90%
    const double y10 = m_start + 0.1 * delta;
    const double y90 = m_start + 0.9 * delta;
    double t10 = -1, t90 = -1;
    for (const QPointF &s : m_samples) {
        if (t10 < 0 && dir * (s.y() - y10) >= 0) t10 = s.x();
        if (t90 < 0 && dir * (s.y() - y90) >= 0) { t90 = s.x(); break; }
    }
    double rise = (t10 >= 0 && t90 >= 0) ? (t90 - t10) : 0;

    // 调节时间: 最后一次离开 ±2% 带的时刻
    const double band = 0.02 * std::fabs(delta);
    double settle = 0;
    for (const QPointF &s : m_samples)
        if (std::fabs(s.y() - m_target) > band) settle = s.x();

    m.riseTime = rise;
    m.overshoot = overshoot;
    m.settlingTime = settle;
    m.steadyError = finalV - m_target;
    m.finalValue = finalV;
    m.valid = true;
    return m;
}
