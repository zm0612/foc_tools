// MotorSimulator.cpp
#include "sim/MotorSimulator.h"
#include "core/Protocol.h"
#include <QTimer>
#include <cmath>
#include <algorithm>

MotorSimulator::MotorSimulator(QObject *parent) : ITransport(parent)
{
    fl_parser_init(&m_parser);
    // 默认 PID (与参考固件一致)
    m_pid[FL_LOOP_CURRENT]  = {0.5f, 10.0f, 0.0f, 12.0f, 12.0f};
    m_pid[FL_LOOP_VELOCITY] = {0.2f,  2.0f, 0.0f, 20.0f, 20.0f};
    m_pid[FL_LOOP_POSITION] = {20.0f, 0.0f, 0.0f, 50.0f, 50.0f};

    m_timer = new QTimer(this);
    m_timer->setTimerType(Qt::PreciseTimer);
    m_timer->setInterval(1);   // 1 kHz 控制步
    connect(m_timer, &QTimer::timeout, this, &MotorSimulator::onTick);
}

bool MotorSimulator::open()
{
    if (m_running) return true;
    m_running = true;
    m_tMs = 0;
    m_lastTelemMs = 0;
    m_clock.restart();
    m_timer->start();
    emit opened();
    return true;
}

void MotorSimulator::close()
{
    if (!m_running) return;
    m_running = false;
    m_timer->stop();
    emit closed();
}

bool MotorSimulator::isOpen() const { return m_running; }

qint64 MotorSimulator::write(const QByteArray &data)
{
    const auto *p = reinterpret_cast<const uint8_t *>(data.constData());
    fl_frame_t f;
    for (int i = 0; i < data.size(); ++i)
        if (fl_parser_push(&m_parser, p[i], &f))
            handleFrame(f);
    return data.size();
}

QString MotorSimulator::description() const { return tr("内置仿真器"); }

void MotorSimulator::sendToHost(const QByteArray &frame)
{
    if (!frame.isEmpty()) emit dataReceived(frame);
}

void MotorSimulator::handleFrame(const fl_frame_t &f)
{
    switch (f.type) {
    case FL_MSG_PING: {
        quint32 tok;
        if (fl_decode_u32(&f, &tok) == 0) sendToHost(Protocol::pong(tok));
        break;
    }
    case FL_MSG_SET_MODE:
        fl_decode_set_mode(&f, &m_mode);
        m_integVel = 0;
        sendToHost(Protocol::ack(f.type));
        break;
    case FL_MSG_SET_TARGET:
        fl_decode_set_target(&f, &m_target);
        break;
    case FL_MSG_SET_PID: {
        quint8 loop; fl_pid_t pid;
        if (fl_decode_set_pid(&f, &loop, &pid) == 0 && loop < FL_LOOP_COUNT) {
            m_pid[loop] = pid;
            sendToHost(Protocol::ack(f.type));
        }
        break;
    }
    case FL_MSG_STOP:
        m_mode = FL_MODE_IDLE; m_enabled = false; m_target = 0; m_integVel = 0;
        sendToHost(Protocol::ack(f.type));
        break;
    case FL_MSG_ENABLE: {
        quint8 on; if (fl_decode_enable(&f, &on) == 0) m_enabled = on;
        sendToHost(Protocol::ack(f.type));
        break;
    }
    case FL_MSG_SET_TELEM_RATE:
        fl_decode_set_telem_rate(&f, &m_telemHz);
        sendToHost(Protocol::ack(f.type));
        break;
    case FL_MSG_REQUEST_PARAMS:
        sendParams();
        break;
    default:
        break;
    }
}

void MotorSimulator::sendParams()
{
    fl_params_t p;
    p.pole_pairs     = (uint8_t)m_polePairs;
    p.v_bus_nominal  = 24.0f;
    p.velocity_limit = 200.0f;
    p.voltage_limit  = 12.0f;
    p.mode           = m_mode;
    for (int i = 0; i < FL_LOOP_COUNT; ++i) p.pid[i] = m_pid[i];
    sendToHost(Protocol::params(p));
}

void MotorSimulator::step(double dt)
{
    // --- 控制律: 级联 PID ---
    double iqTarget = 0.0;
    if (m_enabled && m_mode != FL_MODE_IDLE) {
        switch (m_mode) {
        case FL_MODE_TORQUE:
            iqTarget = m_target;
            break;
        case FL_MODE_VELOCITY: {
            double err = m_target - m_vel;
            m_integVel += err * dt;
            double L = m_pid[FL_LOOP_VELOCITY].integ_limit;
            m_integVel = std::clamp(m_integVel, -L, L);
            iqTarget = m_pid[FL_LOOP_VELOCITY].kp * err
                     + m_pid[FL_LOOP_VELOCITY].ki * m_integVel;
            break;
        }
        case FL_MODE_POSITION: {
            double perr = m_target - m_angle;
            double vref = m_pid[FL_LOOP_POSITION].kp * perr;
            vref = std::clamp(vref, -200.0, 200.0);
            double verr = vref - m_vel;
            m_integVel += verr * dt;
            double L = m_pid[FL_LOOP_VELOCITY].integ_limit;
            m_integVel = std::clamp(m_integVel, -L, L);
            iqTarget = m_pid[FL_LOOP_VELOCITY].kp * verr
                     + m_pid[FL_LOOP_VELOCITY].ki * m_integVel;
            break;
        }
        default: break;
        }
    } else {
        m_integVel = 0;
    }

    double outL = m_pid[FL_LOOP_CURRENT].out_limit;
    m_iq = std::clamp(iqTarget, -outL, outL);
    m_id = 0.0;  // FOC 保持 id≈0

    // --- 机械动力学: J dω/dt = Kt*iq - B*ω - τ_friction ---
    const double Kt = 0.08, J = 0.0012, B = 0.0008, tc = 0.010;
    double tfric = (m_vel > 0 ? tc : (m_vel < 0 ? -tc : 0.0));
    double domega = (Kt * m_iq - B * m_vel - tfric) / J;
    m_vel += domega * dt;
    m_vel = std::clamp(m_vel, -1500.0, 1500.0);
    m_angle += m_vel * dt;

    // 温度: 随 |iq| 缓慢升温/降温
    double tempTarget = 25.0 + std::fabs(m_iq) * 2.0;
    m_temp += (tempTarget - m_temp) * std::min(1.0, dt * 0.5);
}

void MotorSimulator::sendTelemetry()
{
    // 测量侧加一点点纹波, 让曲线更真实
    m_noise = m_noise * 1664525u + 1013904223u;
    double ripple = ((int)(m_noise >> 16) - 32768) / 32768.0 * 0.02;

    double el = std::fmod(m_angle * m_polePairs, 2.0 * foc::kPi);
    if (el < 0) el += 2.0 * foc::kPi;

    fl_telemetry_t t;
    t.t_ms        = (uint32_t)m_tMs;
    t.angle       = (float)m_angle;
    t.angle_el    = (float)el;
    t.velocity    = (float)(m_vel + ripple * 5.0);
    t.target      = m_target;
    t.iq          = (float)(m_iq + ripple);
    t.id          = (float)(m_id + ripple * 0.5);
    t.uq          = (float)(m_iq * 0.5 + m_vel * 0.08);
    t.ud          = 0.0f;
    t.v_bus       = 24.0f;
    t.i_bus       = (float)(std::fabs(m_iq) * 0.5);
    t.temperature = (float)m_temp;
    t.mode        = m_mode;
    t.flags       = 0;
    if (m_enabled)                              t.flags |= FL_FLAG_ENABLED;
    if (m_temp > 60.0)                          t.flags |= FL_FLAG_OVERTEMP;
    if (std::fabs(m_iq) >= m_pid[FL_LOOP_CURRENT].out_limit * 0.98) t.flags |= FL_FLAG_OVERCURRENT;

    sendToHost(Protocol::telemetry(t));
}

void MotorSimulator::onTick()
{
    double now = m_clock.nsecsElapsed() / 1.0e6;   // ms
    double dt = (now - m_tMs) / 1000.0;            // s
    if (dt <= 0) return;
    if (dt > 0.05) dt = 0.05;                      // 防止卡顿造成大步长
    m_tMs = now;

    step(dt);

    if (m_telemHz > 0) {
        double period = 1000.0 / m_telemHz;
        if (now - m_lastTelemMs >= period) {
            m_lastTelemMs = now;
            sendTelemetry();
        }
    }
}
