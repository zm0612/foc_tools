// test_step.cpp -- 阶跃响应分析器单元测试
#include <QtTest/QtTest>
#include <cmath>
#include "core/StepAnalyzer.h"

class TestStep : public QObject
{
    Q_OBJECT
private slots:
    // 欠阻尼二阶阶跃: 应检出正超调、终值≈目标、稳态误差≈0
    void underdampedResponse()
    {
        StepAnalyzer a;
        a.begin(0.0, 1.0, 0.0);

        const double zeta = 0.4, wn = 10.0;
        const double wd = wn * std::sqrt(1 - zeta * zeta);
        for (int i = 0; i <= 3000; ++i) {
            double t = i * 0.001;
            double y = 1.0 - std::exp(-zeta * wn * t) *
                       (std::cos(wd * t) + (zeta * wn / wd) * std::sin(wd * t));
            a.add(t, y);
        }
        StepMetrics m = a.compute();
        QVERIFY(m.valid);
        QVERIFY2(m.overshoot > 15 && m.overshoot < 35,
                 qPrintable(QString::number(m.overshoot)));
        QVERIFY(std::fabs(m.finalValue - 1.0) < 0.05);
        QVERIFY(std::fabs(m.steadyError) < 0.05);
        QVERIFY(m.riseTime > 0);
        QVERIFY(m.settlingTime > 0);
    }

    // 过阻尼(一阶)阶跃: 超调≈0
    void overdampedNoOvershoot()
    {
        StepAnalyzer a;
        a.begin(0.0, 2.0, 0.0);
        for (int i = 0; i <= 2000; ++i) {
            double t = i * 0.001;
            double y = 2.0 * (1.0 - std::exp(-t / 0.2));
            a.add(t, y);
        }
        StepMetrics m = a.compute();
        QVERIFY(m.valid);
        QVERIFY2(m.overshoot < 2.0, qPrintable(QString::number(m.overshoot)));
        QVERIFY(std::fabs(m.finalValue - 2.0) < 0.05);
    }
};

QTEST_GUILESS_MAIN(TestStep)
#include "test_step.moc"
