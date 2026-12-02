/*
 * ESP32 FOC-Link 参考固件 (Arduino)
 * ---------------------------------------------------------------------------
 * 演示如何让 ESP32 与上位机 foc-tools 对接:
 *   - 串口 (USB) 与 WiFi(TCP) 双通道, 协议内容一致
 *   - 解析上位机命令 (模式/目标/PID/使能/停机/遥测频率/PING)
 *   - 定时上报遥测
 *
 * 本示例内置一个“极简电机 + 级联PID”仿真, 让你在没接真实电机时也能
 * 立刻看到上位机动起来。接真实电机时, 把标有 >>> REAL FOC 的位置换成
 * 你的 FOC 代码 (例如 SimpleFOC 的 motor.move()/motor.loopFOC() 与传感器读数)。
 *
 * 使用:
 *   1) 把 foc_link.h 和 foc_link.c 复制到本 .ino 所在目录 (Arduino 会自动编译 .c)
 *   2) 按需填写 WiFi 账号密码 (不填则只用串口)
 *   3) 上传。上位机串口波特率选 921600, 或用 WiFi 连 ESP32 的 IP:5555
 *
 * License: MIT
 */
#include <Arduino.h>
#include "foc_link.h"

// ====== 配置 ===============================================================
#define USE_WIFI        0                 // 置 1 启用 WiFi(TCP)
#define WIFI_SSID       "your-ssid"
#define WIFI_PASS       "your-pass"
#define TCP_PORT        5555
#define UART_BAUD       921600
#define POLE_PAIRS      7

#if USE_WIFI
#include <WiFi.h>
static WiFiServer   g_server(TCP_PORT);
static WiFiClient   g_client;
#endif

// ====== 运行状态 ===========================================================
static fl_parser_t  g_parser;
static uint8_t      g_mode   = FL_MODE_IDLE;
static bool         g_enabled = false;
static float        g_target = 0.0f;
static uint16_t     g_telem_hz = 100;
static fl_pid_t     g_pid[FL_LOOP_COUNT] = {
    {0.5f, 10.0f, 0.0f, 12.0f, 12.0f},   // current
    {0.2f,  2.0f, 0.0f, 20.0f, 20.0f},   // velocity
    {20.0f, 0.0f, 0.0f, 50.0f, 50.0f},   // position
};

// 仿真电机状态
static float s_angle = 0, s_vel = 0, s_iq = 0, s_id = 0, s_integ = 0;

// ====== 发送辅助 (同时发到可用的通道) ======================================
static void link_write(const uint8_t *buf, int n) {
    Serial.write(buf, n);
#if USE_WIFI
    if (g_client && g_client.connected()) g_client.write(buf, n);
#endif
}

static void send_params() {
    fl_params_t p;
    p.pole_pairs = POLE_PAIRS;
    p.v_bus_nominal = 24.0f;
    p.velocity_limit = 200.0f;
    p.voltage_limit = 12.0f;
    p.mode = g_mode;
    for (int i = 0; i < FL_LOOP_COUNT; i++) p.pid[i] = g_pid[i];
    uint8_t buf[FL_MAX_FRAME];
    int n = fl_encode_params(buf, sizeof(buf), &p);
    if (n > 0) link_write(buf, n);
}

static void send_ack(uint8_t type) {
    uint8_t buf[FL_MAX_FRAME];
    int n = fl_encode_ack(buf, sizeof(buf), type);
    if (n > 0) link_write(buf, n);
}

// ====== 命令处理 ===========================================================
static void handle_frame(const fl_frame_t *f) {
    switch (f->type) {
    case FL_MSG_PING: {
        uint32_t tok; if (fl_decode_u32(f, &tok) == 0) {
            uint8_t b[FL_MAX_FRAME]; int n = fl_encode_pong(b, sizeof(b), tok);
            if (n > 0) link_write(b, n);
        }
        break;
    }
    case FL_MSG_SET_MODE:
        fl_decode_set_mode(f, &g_mode); g_integ = 0; send_ack(f->type); break;
    case FL_MSG_SET_TARGET:
        fl_decode_set_target(f, &g_target); break;
    case FL_MSG_SET_PID: {
        uint8_t loop; fl_pid_t pid;
        if (fl_decode_set_pid(f, &loop, &pid) == 0 && loop < FL_LOOP_COUNT) {
            g_pid[loop] = pid; send_ack(f->type);
        }
        break;
    }
    case FL_MSG_STOP:
        g_mode = FL_MODE_IDLE; g_enabled = false; g_target = 0; g_integ = 0;
        send_ack(f->type); break;
    case FL_MSG_ENABLE: {
        uint8_t on; if (fl_decode_enable(f, &on) == 0) g_enabled = on;
        send_ack(f->type); break;
    }
    case FL_MSG_SET_TELEM_RATE:
        fl_decode_set_telem_rate(f, &g_telem_hz); send_ack(f->type); break;
    case FL_MSG_REQUEST_PARAMS:
        send_params(); break;
    default: break;
    }
}

static void feed_bytes(const uint8_t *data, int n) {
    fl_frame_t f;
    for (int i = 0; i < n; i++)
        if (fl_parser_push(&g_parser, data[i], &f)) handle_frame(&f);
}

// ====== 极简电机仿真 (>>> REAL FOC: 换成真实 FOC + 传感器) =================
static void motor_step(float dt) {
    if (!g_enabled || g_mode == FL_MODE_IDLE) {
        s_iq *= 0.9f; s_vel *= 0.98f;
    } else if (g_mode == FL_MODE_VELOCITY) {
        float err = g_target - s_vel;
        g_integ += err * dt;
        float L = g_pid[FL_LOOP_VELOCITY].integ_limit;
        if (g_integ >  L) g_integ =  L; if (g_integ < -L) g_integ = -L;
        s_iq = g_pid[FL_LOOP_VELOCITY].kp * err + g_pid[FL_LOOP_VELOCITY].ki * g_integ;
    } else if (g_mode == FL_MODE_POSITION) {
        float perr = g_target - s_angle;
        float vref = g_pid[FL_LOOP_POSITION].kp * perr;
        float verr = vref - s_vel;
        s_iq = g_pid[FL_LOOP_VELOCITY].kp * verr;
    } else { // TORQUE
        s_iq = g_target;
    }
    float Lo = g_pid[FL_LOOP_CURRENT].out_limit;
    if (s_iq >  Lo) s_iq =  Lo; if (s_iq < -Lo) s_iq = -Lo;
    // 简化动力学: 加速度 ∝ 电流
    s_vel += (s_iq * 25.0f - s_vel * 0.5f) * dt;
    s_angle += s_vel * dt;
}

static void send_telemetry() {
    float el = fmodf(s_angle * POLE_PAIRS, 2.0f * PI);
    if (el < 0) el += 2.0f * PI;
    fl_telemetry_t t;
    t.t_ms = millis();
    t.angle = s_angle; t.angle_el = el;
    t.velocity = s_vel; t.target = g_target;
    t.iq = s_iq; t.id = s_id;
    t.uq = s_iq * 2.0f; t.ud = 0;
    t.v_bus = 24.0f; t.i_bus = fabsf(s_iq) * 0.6f;
    t.temperature = 30.0f + fabsf(s_iq);
    t.mode = g_mode;
    t.flags = (g_enabled ? FL_FLAG_ENABLED : 0);
    uint8_t buf[FL_MAX_FRAME];
    int n = fl_encode_telemetry(buf, sizeof(buf), &t);
    if (n > 0) link_write(buf, n);
}

// ====== Arduino 生命周期 ===================================================
void setup() {
    Serial.begin(UART_BAUD);
    fl_parser_init(&g_parser);
#if USE_WIFI
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 10000) delay(200);
    g_server.begin();
#endif
}

void loop() {
    static uint32_t last_ctrl = 0, last_telem = 0;
    uint32_t now = millis();

    // 读串口
    while (Serial.available()) { uint8_t b = Serial.read(); feed_bytes(&b, 1); }
#if USE_WIFI
    if (!g_client || !g_client.connected()) { g_client = g_server.available(); }
    if (g_client && g_client.connected())
        while (g_client.available()) { uint8_t b = g_client.read(); feed_bytes(&b, 1); }
#endif

    // 1kHz 控制步
    if (now - last_ctrl >= 1) { motor_step((now - last_ctrl) * 0.001f); last_ctrl = now; }

    // 遥测
    if (g_telem_hz > 0 && (now - last_telem) >= (uint32_t)(1000 / g_telem_hz)) {
        send_telemetry(); last_telem = now;
    }
}
