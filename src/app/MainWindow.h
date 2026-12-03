// MainWindow.h -- 主窗口: 连接栏 + FOC仪表盘 + 仪表 + 曲线/报文 + 控制/PID + 录制/设置
#pragma once

#include <QMainWindow>
#include <QElapsedTimer>
#include "link/MotorLink.h"
#include "core/StepAnalyzer.h"

class ConnectionBar;
class StatusConsole;
class GaugeWidget;
class PlotWidget;
class ControlPanel;
class PidTunerWidget;
class MetricGaugeWidget;
class QLabel;
class QFile;
class QTimer;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    void startSimulator(bool demoSpin = false);
    void autoConnect(ITransport *t);   // 供 --connect: 直接连接指定传输

protected:
    void closeEvent(QCloseEvent *e) override;

private slots:
    void onConnectRequested(ITransport *t);
    void onDisconnectRequested();
    void onStateChanged(MotorLink::State s);
    void onTelemetry(const fl_telemetry_t &t);
    void onParams(const fl_params_t &p);
    void onStepTestRequested(float velocityRpm);
    void onStepStopRequested();   // 阶跃测试区"停止"按钮 (等同急停)
    void finishStepTest();

private:
    void buildDocks();
    void buildMenu();
    void wireLink();
    QWidget *buildMotorColumn();   // 仪表 + 可选指标 合并成的右侧一列
    void updateMetricGauges();     // 刷新两个可选指标仪表
    void startRecording();
    void stopRecording();

    MotorLink     *m_link = nullptr;
    ConnectionBar *m_conn = nullptr;
    StatusConsole *m_console = nullptr;
    PlotWidget    *m_plot = nullptr;
    ControlPanel  *m_control = nullptr;
    PidTunerWidget *m_pid = nullptr;

    GaugeWidget *m_gRpm = nullptr;
    GaugeWidget *m_gAngle = nullptr;
    GaugeWidget *m_gTemp = nullptr;
    MetricGaugeWidget *m_metric1 = nullptr;
    MetricGaugeWidget *m_metric2 = nullptr;
    QLabel *m_flagsLabel = nullptr;

    // 遥测/参数/速率缓存 (供可选指标仪表使用)
    fl_telemetry_t m_telemetry{};
    fl_params_t    m_params{};
    double m_telemetryRate = 0.0;
    double m_velLimitRads = 200.0;

    // 阶跃测试
    QElapsedTimer m_clock;
    StepAnalyzer  m_step;
    QTimer       *m_stepTimer = nullptr;

    // 录制
    QFile *m_recordFile = nullptr;
};
