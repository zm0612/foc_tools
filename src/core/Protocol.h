// Protocol.h -- 把 foc_link 的 C 编解码封装为 Qt 信号/命令构造器
#pragma once

#include <QObject>
#include <QByteArray>
#include "core/Types.h"

class Protocol : public QObject
{
    Q_OBJECT
public:
    explicit Protocol(QObject *parent = nullptr);

    void reset();
    // 喂入收到的原始字节, 解析出完整帧并发对应信号
    void feed(const QByteArray &bytes);

    // ---- 命令构造 (PC -> MCU) ----
    static QByteArray setMode(quint8 mode);
    static QByteArray setTarget(float target);
    static QByteArray setPid(quint8 loop, const fl_pid_t &pid);
    static QByteArray stop();
    static QByteArray enable(bool on);
    static QByteArray setTelemetryRate(quint16 hz);
    static QByteArray requestParams();
    static QByteArray ping(quint32 token);
    static QByteArray text(const QString &s);

    // ---- 响应/遥测构造 (MCU/仿真器 -> PC) ----
    static QByteArray telemetry(const fl_telemetry_t &t);
    static QByteArray params(const fl_params_t &p);
    static QByteArray ack(quint8 type);
    static QByteArray pong(quint32 token);
    static QByteArray log(quint8 level, const QString &s);

signals:
    void telemetryReceived(const fl_telemetry_t &t);
    void paramsReceived(const fl_params_t &p);
    void logReceived(int level, const QString &msg);
    void ackReceived(int type);
    void nackReceived(int type, int reason);
    void pongReceived(quint32 token);
    // 每解析出一帧都会发 (供状态台原始显示)
    void frameReceived(int type, const QByteArray &payload);

private:
    fl_parser_t m_parser;
};
