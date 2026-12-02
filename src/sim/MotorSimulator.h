// MotorSimulator.h -- 电机 + 级联PID 仿真, 实现 ITransport 作为"仿真传输"
// 既用于进程内演示(MotorLink 直接挂它), 也被 SimServer 复用做 TCP/串口服务端。
#pragma once

#include "transport/ITransport.h"
#include "core/Types.h"
#include <QElapsedTimer>

class QTimer;

class MotorSimulator : public ITransport
{
    Q_OBJECT
public:
    explicit MotorSimulator(QObject *parent = nullptr);

    bool open() override;              // 启动仿真步进
    void close() override;
    bool isOpen() const override;
    qint64 write(const QByteArray &data) override;  // 喂入命令字节
    QString description() const override;

private slots:
    void onTick();

private:
    void handleFrame(const fl_frame_t &f);
    void sendToHost(const QByteArray &frame);   // -> dataReceived()
    void sendTelemetry();
    void sendParams();
    void step(double dt);

    fl_parser_t   m_parser;
    QTimer       *m_timer = nullptr;
    QElapsedTimer m_clock;
    bool    m_running = false;
    double  m_tMs = 0;          // 仿真经过时间(ms)
    double  m_lastTelemMs = 0;

    // 配置/命令状态
    quint8   m_mode = FL_MODE_IDLE;
    bool     m_enabled = false;
    float    m_target = 0.0f;
    quint16  m_telemHz = 100;
    int      m_polePairs = 7;
    fl_pid_t m_pid[FL_LOOP_COUNT];

    // 物理状态
    double m_angle = 0, m_vel = 0, m_iq = 0, m_id = 0;
    double m_integVel = 0, m_temp = 25.0;
    quint32 m_noise = 0;
};
