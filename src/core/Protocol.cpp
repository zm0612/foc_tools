// Protocol.cpp
#include "core/Protocol.h"

Protocol::Protocol(QObject *parent) : QObject(parent)
{
    static bool registered = false;
    if (!registered) {
        qRegisterMetaType<fl_telemetry_t>("fl_telemetry_t");
        qRegisterMetaType<fl_params_t>("fl_params_t");
        registered = true;
    }
    fl_parser_init(&m_parser);
}

void Protocol::reset() { fl_parser_init(&m_parser); }

void Protocol::feed(const QByteArray &bytes)
{
    fl_frame_t f;
    const auto *p = reinterpret_cast<const uint8_t *>(bytes.constData());
    for (int i = 0; i < bytes.size(); ++i) {
        if (!fl_parser_push(&m_parser, p[i], &f))
            continue;

        emit frameReceived(f.type,
            QByteArray(reinterpret_cast<const char *>(f.payload), f.len));

        switch (f.type) {
        case FL_MSG_TELEMETRY: {
            fl_telemetry_t t;
            if (fl_decode_telemetry(&f, &t) == 0) emit telemetryReceived(t);
            break;
        }
        case FL_MSG_PARAMS: {
            fl_params_t pp;
            if (fl_decode_params(&f, &pp) == 0) emit paramsReceived(pp);
            break;
        }
        case FL_MSG_LOG: {
            int level = f.len > 0 ? f.payload[0] : 0;
            QString msg = f.len > 1
                ? QString::fromUtf8(reinterpret_cast<const char *>(f.payload + 1), f.len - 1)
                : QString();
            emit logReceived(level, msg);
            break;
        }
        case FL_MSG_ACK: {
            quint8 type; if (fl_decode_ack(&f, &type) == 0) emit ackReceived(type);
            break;
        }
        case FL_MSG_NACK: {
            quint8 type, reason;
            if (fl_decode_nack(&f, &type, &reason) == 0) emit nackReceived(type, reason);
            break;
        }
        case FL_MSG_PONG: {
            quint32 tok; if (fl_decode_u32(&f, &tok) == 0) emit pongReceived(tok);
            break;
        }
        default:
            break;
        }
    }
}

// ---------------- 命令构造 ----------------
QByteArray Protocol::setMode(quint8 mode)
{
    QByteArray b(FL_MAX_FRAME, Qt::Uninitialized);
    int n = fl_encode_set_mode(reinterpret_cast<uint8_t *>(b.data()), b.size(), mode);
    if (n < 0) return {}; b.resize(n); return b;
}
QByteArray Protocol::setTarget(float target)
{
    QByteArray b(FL_MAX_FRAME, Qt::Uninitialized);
    int n = fl_encode_set_target(reinterpret_cast<uint8_t *>(b.data()), b.size(), target);
    if (n < 0) return {}; b.resize(n); return b;
}
QByteArray Protocol::setPid(quint8 loop, const fl_pid_t &pid)
{
    QByteArray b(FL_MAX_FRAME, Qt::Uninitialized);
    int n = fl_encode_set_pid(reinterpret_cast<uint8_t *>(b.data()), b.size(),
                              loop, pid.kp, pid.ki, pid.kd, pid.out_limit, pid.integ_limit);
    if (n < 0) return {}; b.resize(n); return b;
}
QByteArray Protocol::stop()
{
    QByteArray b(FL_MAX_FRAME, Qt::Uninitialized);
    int n = fl_encode_stop(reinterpret_cast<uint8_t *>(b.data()), b.size());
    if (n < 0) return {}; b.resize(n); return b;
}
QByteArray Protocol::enable(bool on)
{
    QByteArray b(FL_MAX_FRAME, Qt::Uninitialized);
    int n = fl_encode_enable(reinterpret_cast<uint8_t *>(b.data()), b.size(), on ? 1 : 0);
    if (n < 0) return {}; b.resize(n); return b;
}
QByteArray Protocol::setTelemetryRate(quint16 hz)
{
    QByteArray b(FL_MAX_FRAME, Qt::Uninitialized);
    int n = fl_encode_set_telem_rate(reinterpret_cast<uint8_t *>(b.data()), b.size(), hz);
    if (n < 0) return {}; b.resize(n); return b;
}
QByteArray Protocol::requestParams()
{
    QByteArray b(FL_MAX_FRAME, Qt::Uninitialized);
    int n = fl_encode_request_params(reinterpret_cast<uint8_t *>(b.data()), b.size());
    if (n < 0) return {}; b.resize(n); return b;
}
QByteArray Protocol::ping(quint32 token)
{
    QByteArray b(FL_MAX_FRAME, Qt::Uninitialized);
    int n = fl_encode_ping(reinterpret_cast<uint8_t *>(b.data()), b.size(), token);
    if (n < 0) return {}; b.resize(n); return b;
}
QByteArray Protocol::text(const QString &s)
{
    QByteArray u = s.toUtf8();
    QByteArray b(FL_MAX_FRAME, Qt::Uninitialized);
    int n = fl_encode_text(reinterpret_cast<uint8_t *>(b.data()), b.size(), u.constData());
    if (n < 0) return {}; b.resize(n); return b;
}

// ---------------- 响应/遥测构造 ----------------
QByteArray Protocol::telemetry(const fl_telemetry_t &t)
{
    QByteArray b(FL_MAX_FRAME, Qt::Uninitialized);
    int n = fl_encode_telemetry(reinterpret_cast<uint8_t *>(b.data()), b.size(), &t);
    if (n < 0) return {}; b.resize(n); return b;
}
QByteArray Protocol::params(const fl_params_t &p)
{
    QByteArray b(FL_MAX_FRAME, Qt::Uninitialized);
    int n = fl_encode_params(reinterpret_cast<uint8_t *>(b.data()), b.size(), &p);
    if (n < 0) return {}; b.resize(n); return b;
}
QByteArray Protocol::ack(quint8 type)
{
    QByteArray b(FL_MAX_FRAME, Qt::Uninitialized);
    int n = fl_encode_ack(reinterpret_cast<uint8_t *>(b.data()), b.size(), type);
    if (n < 0) return {}; b.resize(n); return b;
}
QByteArray Protocol::pong(quint32 token)
{
    QByteArray b(FL_MAX_FRAME, Qt::Uninitialized);
    int n = fl_encode_pong(reinterpret_cast<uint8_t *>(b.data()), b.size(), token);
    if (n < 0) return {}; b.resize(n); return b;
}
QByteArray Protocol::log(quint8 level, const QString &s)
{
    QByteArray u = s.toUtf8();
    QByteArray b(FL_MAX_FRAME, Qt::Uninitialized);
    int n = fl_encode_log(reinterpret_cast<uint8_t *>(b.data()), b.size(), level, u.constData());
    if (n < 0) return {}; b.resize(n); return b;
}
