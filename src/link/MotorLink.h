// MotorLink.h -- 高层链路: 组合 Protocol + ITransport, 提供高层命令与链路健康监测
#pragma once

#include <QObject>
#include <QElapsedTimer>
#include "core/Types.h"

class Protocol;
class ITransport;
class QTimer;

class MotorLink : public QObject
{
    Q_OBJECT
public:
    enum State { Disconnected, Connecting, Connected };
    Q_ENUM(State)

    explicit MotorLink(QObject *parent = nullptr);

    // 接管传输所有权并发起连接
    void connectTransport(ITransport *t);
    void disconnectTransport();

    State   state() const { return m_state; }
    bool    isConnected() const { return m_state == Connected; }
    QString transportDescription() const;

    const fl_telemetry_t &lastTelemetry() const { return m_lastTelem; }
    const fl_params_t    &lastParams() const { return m_lastParams; }
    bool haveParams() const { return m_haveParams; }

    void setAutoReconnect(bool on) { m_autoReconnect = on; }
    void setWatchdogTimeoutMs(int ms) { m_watchdogMs = ms; }
    void setDefaultTelemetryRate(int hz) { m_defaultTelemHz = hz; }

public slots:
    // 高层命令
    void setMode(quint8 mode);
    void setTarget(float target);
    void setPid(quint8 loop, const fl_pid_t &pid);
    void stop();
    void enable(bool on);
    void setTelemetryRate(quint16 hz);
    void requestParams();
    void sendText(const QString &s);
    void sendRaw(const QByteArray &frame);

signals:
    void stateChanged(MotorLink::State s);
    void telemetry(const fl_telemetry_t &t);
    void params(const fl_params_t &p);
    void logMessage(int level, const QString &msg);
    void ack(int type);
    void nack(int type, int reason);
    void telemetryRateChanged(double hz);
    void latencyChanged(double ms);
    void linkStale(bool stale);
    void errorMessage(const QString &msg);
    void frameSent(int type, const QByteArray &payload);
    void frameReceived(int type, const QByteArray &payload);

private slots:
    void onTransportOpened();
    void onTransportClosed();
    void onTransportError(const QString &msg);
    void onTelemetry(const fl_telemetry_t &t);
    void onParams(const fl_params_t &p);
    void onPong(quint32 token);
    void onWatchdog();
    void onPingTick();
    void onRateTick();
    void onReconnect();

private:
    void send(const QByteArray &frame);
    void setState(State s);
    void startHealthTimers();
    void stopHealthTimers();

    Protocol   *m_proto = nullptr;
    ITransport *m_transport = nullptr;
    State m_state = Disconnected;

    fl_telemetry_t m_lastTelem{};
    fl_params_t    m_lastParams{};
    bool m_haveParams = false;

    QElapsedTimer m_clock;

    QTimer *m_watchdog = nullptr;
    int  m_watchdogMs = 1500;
    bool m_stale = false;

    QTimer *m_pingTimer = nullptr;
    qint64  m_pingSentNs = 0;
    quint32 m_pingToken = 0;
    bool    m_pingPending = false;

    QTimer *m_rateTimer = nullptr;
    int     m_telemCount = 0;

    QTimer *m_reconnectTimer = nullptr;
    bool    m_autoReconnect = false;
    bool    m_wantConnected = false;

    int m_defaultTelemHz = 100;
};
