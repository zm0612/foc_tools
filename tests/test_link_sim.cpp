// test_link_sim.cpp -- MotorLink + MotorSimulator 端到端集成测试 (无 GUI)
#include <QtTest/QtTest>
#include "link/MotorLink.h"
#include "sim/MotorSimulator.h"
#include "core/Types.h"

class TestLinkSim : public QObject
{
    Q_OBJECT

private slots:
    // 连接仿真器后应进入 Connected 且收到参数回传
    void connectsAndGetsParams()
    {
        MotorLink link;
        bool gotParams = false;
        connect(&link, &MotorLink::params, this, [&](const fl_params_t &) { gotParams = true; });

        link.connectTransport(new MotorSimulator());
        QTRY_VERIFY_WITH_TIMEOUT(link.isConnected(), 2000);
        QTRY_VERIFY_WITH_TIMEOUT(gotParams, 2000);
        QVERIFY(link.haveParams());
        QCOMPARE(link.lastParams().pole_pairs, uint8_t(7));
    }

    // 速度模式: 下发目标后速度应收敛到目标附近
    void velocityConverges()
    {
        MotorLink link;
        double lastVel = 0;
        bool gotTelem = false;
        connect(&link, &MotorLink::telemetry, this, [&](const fl_telemetry_t &t) {
            lastVel = t.velocity; gotTelem = true;
        });

        link.connectTransport(new MotorSimulator());
        QTRY_VERIFY_WITH_TIMEOUT(link.isConnected(), 2000);
        QTRY_VERIFY_WITH_TIMEOUT(gotTelem, 2000);

        link.setMode(FL_MODE_VELOCITY);
        link.enable(true);
        link.setTarget(50.0f);

        // 等待收敛
        QTRY_VERIFY_WITH_TIMEOUT(qAbs(lastVel - 50.0) < 6.0, 4000);
        QVERIFY2(qAbs(lastVel - 50.0) < 6.0,
                 qPrintable(QStringLiteral("最终速度=%1").arg(lastVel)));
    }

    // 位置模式: 下发目标角度后角度应收敛
    void positionConverges()
    {
        MotorLink link;
        double lastAngle = 0;
        connect(&link, &MotorLink::telemetry, this, [&](const fl_telemetry_t &t) {
            lastAngle = t.angle;
        });
        link.connectTransport(new MotorSimulator());
        QTRY_VERIFY_WITH_TIMEOUT(link.isConnected(), 2000);

        link.setMode(FL_MODE_POSITION);
        link.enable(true);
        link.setTarget(3.0f);   // 3 rad

        QTRY_VERIFY_WITH_TIMEOUT(qAbs(lastAngle - 3.0) < 0.2, 5000);
        QVERIFY2(qAbs(lastAngle - 3.0) < 0.2,
                 qPrintable(QStringLiteral("最终角度=%1").arg(lastAngle)));
    }

    // STOP 后应失能, 速度衰减
    void stopDisables()
    {
        MotorLink link;
        fl_telemetry_t last{};
        connect(&link, &MotorLink::telemetry, this, [&](const fl_telemetry_t &t) { last = t; });
        link.connectTransport(new MotorSimulator());
        QTRY_VERIFY_WITH_TIMEOUT(link.isConnected(), 2000);

        link.setMode(FL_MODE_VELOCITY);
        link.enable(true);
        link.setTarget(80.0f);
        QTRY_VERIFY_WITH_TIMEOUT(last.velocity > 20.0, 3000);

        link.stop();
        QTest::qWait(1500);
        QVERIFY((last.flags & FL_FLAG_ENABLED) == 0);
        QVERIFY(qAbs(last.velocity) < qAbs(80.0));   // 已在衰减
    }

    // 遥测速率应被统计并上报 (默认 100Hz 附近)
    void telemetryRateReported()
    {
        MotorLink link;
        double rate = 0;
        connect(&link, &MotorLink::telemetryRateChanged, this, [&](double hz) { rate = hz; });
        link.connectTransport(new MotorSimulator());
        QTRY_VERIFY_WITH_TIMEOUT(link.isConnected(), 2000);
        QTRY_VERIFY_WITH_TIMEOUT(rate > 50.0, 3000);   // 宽松下界
    }
};

QTEST_GUILESS_MAIN(TestLinkSim)
#include "test_link_sim.moc"
