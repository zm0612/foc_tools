// Types.h -- C++ 侧公共类型、单位换算、元类型声明
#pragma once

#include <QMetaType>
#include <QString>
#include <cmath>

extern "C" {
#include "foc_link.h"
}

// 让遥测/参数结构体可用于 Qt 信号(含队列连接)与 QSignalSpy
Q_DECLARE_METATYPE(fl_telemetry_t)
Q_DECLARE_METATYPE(fl_params_t)

namespace foc {

// ---- 单位换算 ----
constexpr double kPi = 3.14159265358979323846;
inline double radToDeg(double r)  { return r * 180.0 / kPi; }
inline double degToRad(double d)  { return d * kPi / 180.0; }
inline double radsToRpm(double w) { return w * 60.0 / (2.0 * kPi); }
inline double rpmToRads(double n) { return n * 2.0 * kPi / 60.0; }

// ---- 名称表 ----
inline QString modeName(quint8 m)
{
    switch (m) {
    case FL_MODE_IDLE:     return QStringLiteral("停机");
    case FL_MODE_TORQUE:   return QStringLiteral("力矩");
    case FL_MODE_VELOCITY: return QStringLiteral("速度");
    case FL_MODE_POSITION: return QStringLiteral("位置");
    default:               return QStringLiteral("?");
    }
}

inline QString loopName(quint8 l)
{
    switch (l) {
    case FL_LOOP_CURRENT:  return QStringLiteral("电流环");
    case FL_LOOP_VELOCITY: return QStringLiteral("速度环");
    case FL_LOOP_POSITION: return QStringLiteral("位置环");
    default:               return QStringLiteral("?");
    }
}

inline QString msgTypeName(quint8 t)
{
    switch (t) {
    case FL_MSG_PING:           return QStringLiteral("PING");
    case FL_MSG_SET_MODE:       return QStringLiteral("SET_MODE");
    case FL_MSG_SET_TARGET:     return QStringLiteral("SET_TARGET");
    case FL_MSG_SET_PID:        return QStringLiteral("SET_PID");
    case FL_MSG_STOP:           return QStringLiteral("STOP");
    case FL_MSG_ENABLE:         return QStringLiteral("ENABLE");
    case FL_MSG_SET_TELEM_RATE: return QStringLiteral("SET_TELEM_RATE");
    case FL_MSG_REQUEST_PARAMS: return QStringLiteral("REQUEST_PARAMS");
    case FL_MSG_TEXT:           return QStringLiteral("TEXT");
    case FL_MSG_PONG:           return QStringLiteral("PONG");
    case FL_MSG_TELEMETRY:      return QStringLiteral("TELEMETRY");
    case FL_MSG_PARAMS:         return QStringLiteral("PARAMS");
    case FL_MSG_LOG:            return QStringLiteral("LOG");
    case FL_MSG_ACK:            return QStringLiteral("ACK");
    case FL_MSG_NACK:           return QStringLiteral("NACK");
    default:                    return QStringLiteral("0x%1").arg(t, 2, 16, QChar('0'));
    }
}

// 由遥测 + 电角反推三相定子电流 (逆 Park/Clarke)，用于可视化
struct PhaseCurrents { double a, b, c; };
inline PhaseCurrents phaseCurrentsFrom(double id, double iq, double angleEl)
{
    // 逆 Park: iα,iβ
    const double c = std::cos(angleEl), s = std::sin(angleEl);
    const double ialpha = id * c - iq * s;
    const double ibeta  = id * s + iq * c;
    // 逆 Clarke: ia,ib,ic
    const double ia = ialpha;
    const double ib = -0.5 * ialpha + (std::sqrt(3.0) / 2.0) * ibeta;
    const double ic = -0.5 * ialpha - (std::sqrt(3.0) / 2.0) * ibeta;
    return { ia, ib, ic };
}

} // namespace foc
