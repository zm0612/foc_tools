// MotorLink.cpp
#include "link/MotorLink.h"
#include "core/Protocol.h"
#include "transport/ITransport.h"
#include <QTimer>

MotorLink::MotorLink(QObject *parent) : QObject(parent)
{
    m_proto = new Protocol(this);
    connect(m_proto, &Protocol::telemetryReceived, this, &MotorLink::onTelemetry);
    connect(m_proto, &Protocol::paramsReceived,    this, &MotorLink::onParams);
    connect(m_proto, &Protocol::pongReceived,      this, &MotorLink::onPong);
    connect(m_proto, &Protocol::logReceived,       this, &MotorLink::logMessage);
    connect(m_proto, &Protocol::ackReceived,       this, &MotorLink::ack);
    connect(m_proto, &Protocol::nackReceived,      this, &MotorLink::nack);
    connect(m_proto, &Protocol::frameReceived,     this, &MotorLink::frameReceived);

    m_clock.start();

    m_watchdog = new QTimer(this);
    m_watchdog->setInterval(m_watchdogMs);
    connect(m_watchdog, &QTimer::timeout, this, &MotorLink::onWatchdog);

    m_pingTimer = new QTimer(this);
    m_pingTimer->setInterval(1000);
    connect(m_pingTimer, &QTimer::timeout, this, &MotorLink::onPingTick);

    m_rateTimer = new QTimer(this);
    m_rateTimer->setInterval(1000);
    connect(m_rateTimer, &QTimer::timeout, this, &MotorLink::onRateTick);

    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    m_reconnectTimer->setInterval(1500);
    connect(m_reconnectTimer, &QTimer::timeout, this, &MotorLink::onReconnect);
}

void MotorLink::connectTransport(ITransport *t)
{
    if (m_transport) disconnectTransport();
    m_transport = t;
    t->setParent(this);
    connect(t, &ITransport::dataReceived, m_proto, &Protocol::feed);
    connect(t, &ITransport::opened,       this, &MotorLink::onTransportOpened);
    connect(t, &ITransport::closed,       this, &MotorLink::onTransportClosed);
    connect(t, &ITransport::errorOccurred,this, &MotorLink::onTransportError);

    m_wantConnected = true;
    m_haveParams = false;
    m_proto->reset();
    setState(Connecting);
    // 串口等同步传输: open() 成功会同步发 opened() 进入 Connected;
    // 失败返回 false, 这里清理并回到未连接, 避免卡在"连接中"。
    if (!t->open()) {
        if (m_transport) {
            m_transport->disconnect(this);
            m_transport->deleteLater();
            m_transport = nullptr;
        }
        stopHealthTimers();
        m_wantConnected = false;
        setState(Disconnected);
    }
}

void MotorLink::disconnectTransport()
{
    m_wantConnected = false;
    m_reconnectTimer->stop();
    stopHealthTimers();
    if (m_transport) {
        m_transport->disconnect(this);   // 防止 close() 回调重入
        m_transport->close();
        m_transport->deleteLater();
        m_transport = nullptr;
    }
    m_haveParams = false;
    setState(Disconnected);
}

QString MotorLink::transportDescription() const
{
    return m_transport ? m_transport->description() : QString();
}

void MotorLink::setState(State s)
{
    if (m_state == s) return;
    m_state = s;
    emit stateChanged(s);
}

void MotorLink::startHealthTimers()
{
    m_watchdog->start(m_watchdogMs);
    m_pingTimer->start();
    m_rateTimer->start();
    m_telemCount = 0;
    m_pingPending = false;
    m_stale = false;
}

void MotorLink::stopHealthTimers()
{
    m_watchdog->stop();
    m_pingTimer->stop();
    m_rateTimer->stop();
}

void MotorLink::onTransportOpened()
{
    setState(Connected);
    startHealthTimers();
    // 连上后拉取参数并设定遥测频率
    requestParams();
    setTelemetryRate((quint16)m_defaultTelemHz);
}

void MotorLink::onTransportClosed()
{
    stopHealthTimers();
    if (m_wantConnected && m_autoReconnect) {
        setState(Connecting);
        m_reconnectTimer->start();
    } else {
        if (m_transport) {
            m_transport->disconnect(this);
            m_transport->deleteLater();
            m_transport = nullptr;
        }
        m_wantConnected = false;
        m_haveParams = false;
        setState(Disconnected);
    }
}

void MotorLink::onTransportError(const QString &msg)
{
    emit errorMessage(msg);
}

void MotorLink::onReconnect()
{
    if (m_wantConnected && m_transport) m_transport->open();
}

void MotorLink::onTelemetry(const fl_telemetry_t &t)
{
    m_lastTelem = t;
    ++m_telemCount;
    m_watchdog->start(m_watchdogMs);   // 喂狗
    if (m_stale) { m_stale = false; emit linkStale(false); }
    emit telemetry(t);
}

void MotorLink::onParams(const fl_params_t &p)
{
    m_lastParams = p;
    m_haveParams = true;
    emit params(p);
}

void MotorLink::onPong(quint32 token)
{
    if (m_pingPending && token == m_pingToken) {
        double ms = (m_clock.nsecsElapsed() - m_pingSentNs) / 1.0e6;
        m_pingPending = false;
        emit latencyChanged(ms);
    }
}

void MotorLink::onWatchdog()
{
    if (!m_stale) { m_stale = true; emit linkStale(true); }
}

void MotorLink::onPingTick()
{
    if (m_state != Connected) return;
    m_pingToken++;
    m_pingSentNs = m_clock.nsecsElapsed();
    m_pingPending = true;
    send(Protocol::ping(m_pingToken));
}

void MotorLink::onRateTick()
{
    emit telemetryRateChanged(m_telemCount);
    m_telemCount = 0;
}

void MotorLink::send(const QByteArray &frame)
{
    if (frame.isEmpty() || !m_transport) return;
    m_transport->write(frame);
    // 供状态台: type 在第4字节, payload 从第7字节起
    if (frame.size() >= 6) {
        int type = (quint8)frame[3];
        int len  = (quint8)frame[4] | ((quint8)frame[5] << 8);
        emit frameSent(type, frame.mid(6, len));
    }
}

// ---------------- 高层命令 ----------------
void MotorLink::setMode(quint8 mode)            { send(Protocol::setMode(mode)); }
void MotorLink::setTarget(float target)         { send(Protocol::setTarget(target)); }
void MotorLink::setPid(quint8 loop, const fl_pid_t &pid) { send(Protocol::setPid(loop, pid)); }
void MotorLink::stop()                          { send(Protocol::stop()); }
void MotorLink::enable(bool on)                 { send(Protocol::enable(on)); }
void MotorLink::setTelemetryRate(quint16 hz)    { send(Protocol::setTelemetryRate(hz)); }
void MotorLink::requestParams()                 { send(Protocol::requestParams()); }
void MotorLink::sendText(const QString &s)      { send(Protocol::text(s)); }
void MotorLink::sendRaw(const QByteArray &frame){ send(frame); }
