/*
 * STM32 (HAL) FOC-Link 接入参考片段
 * ---------------------------------------------------------------------------
 * 这不是完整工程(STM32 工程与具体型号/CubeMX 配置强相关), 而是展示如何把
 * foc_link 接到你的 HAL 工程里。把下面的片段并入你的工程, 并:
 *   - 将 foc_link.c / foc_link.h 加入编译
 *   - 配好一个 UART (如 USART2) + 开启接收中断 (或 DMA)
 *   - 有一个毫秒时基 (HAL_GetTick) 和一个控制定时器 (如 TIM 1kHz)
 *
 * License: MIT
 */
#include "foc_link.h"
#include "main.h"     /* 你的 CubeMX 生成头: 提供 huart2 等句柄 */
#include <math.h>

extern UART_HandleTypeDef huart2;   /* 改成你的串口句柄 */
#define LINK_UART   huart2
#define POLE_PAIRS  7

/* ---- 运行状态 (与 ESP32 示例一致, 这里只给通信骨架) ---- */
static fl_parser_t  g_parser;
static uint8_t      g_rx_byte;
static uint8_t      g_mode = FL_MODE_IDLE;
static volatile uint8_t g_enabled = 0;
static float        g_target = 0.0f;
static uint16_t     g_telem_hz = 100;
static fl_pid_t     g_pid[FL_LOOP_COUNT];

/* 你的真实电机测量值 (由传感器/观测器填充) */
extern float foc_get_angle(void);       /* 机械角 rad (连续)  */
extern float foc_get_velocity(void);    /* rad/s             */
extern float foc_get_iq(void);
extern float foc_get_id(void);
/* 你的真实控制接口 (上位机命令据此生效) */
extern void  foc_set_mode(uint8_t mode);
extern void  foc_set_target(float target);
extern void  foc_enable(uint8_t on);
extern void  foc_set_pid(uint8_t loop, const fl_pid_t *pid);

/* ---- 发送 (阻塞式; 高频可换 DMA/中断发送) ---- */
static void link_write(const uint8_t *buf, int n) {
    HAL_UART_Transmit(&LINK_UART, (uint8_t *)buf, (uint16_t)n, 50);
}

/* ---- 命令分发 ---- */
static void handle_frame(const fl_frame_t *f) {
    uint8_t buf[FL_MAX_FRAME];
    switch (f->type) {
    case FL_MSG_PING: {
        uint32_t tok; if (fl_decode_u32(f, &tok) == 0)
            link_write(buf, fl_encode_pong(buf, sizeof(buf), tok));
        break;
    }
    case FL_MSG_SET_MODE:
        if (fl_decode_set_mode(f, &g_mode) == 0) { foc_set_mode(g_mode);
            link_write(buf, fl_encode_ack(buf, sizeof(buf), f->type)); }
        break;
    case FL_MSG_SET_TARGET:
        if (fl_decode_set_target(f, &g_target) == 0) foc_set_target(g_target);
        break;
    case FL_MSG_SET_PID: {
        uint8_t loop; fl_pid_t pid;
        if (fl_decode_set_pid(f, &loop, &pid) == 0 && loop < FL_LOOP_COUNT) {
            g_pid[loop] = pid; foc_set_pid(loop, &pid);
            link_write(buf, fl_encode_ack(buf, sizeof(buf), f->type));
        }
        break;
    }
    case FL_MSG_STOP:
        g_mode = FL_MODE_IDLE; g_enabled = 0; foc_set_mode(FL_MODE_IDLE); foc_enable(0);
        link_write(buf, fl_encode_ack(buf, sizeof(buf), f->type));
        break;
    case FL_MSG_ENABLE: {
        uint8_t on; if (fl_decode_enable(f, &on) == 0) { g_enabled = on; foc_enable(on);
            link_write(buf, fl_encode_ack(buf, sizeof(buf), f->type)); }
        break;
    }
    case FL_MSG_SET_TELEM_RATE:
        fl_decode_set_telem_rate(f, &g_telem_hz);
        link_write(buf, fl_encode_ack(buf, sizeof(buf), f->type));
        break;
    case FL_MSG_REQUEST_PARAMS: {
        fl_params_t p = {0};
        p.pole_pairs = POLE_PAIRS; p.v_bus_nominal = 24.0f;
        p.velocity_limit = 200.0f; p.voltage_limit = 12.0f; p.mode = g_mode;
        for (int i = 0; i < FL_LOOP_COUNT; i++) p.pid[i] = g_pid[i];
        link_write(buf, fl_encode_params(buf, sizeof(buf), &p));
        break;
    }
    default: break;
    }
}

/* ---- 初始化: 调一次 ---- */
void foclink_init(void) {
    fl_parser_init(&g_parser);
    HAL_UART_Receive_IT(&LINK_UART, &g_rx_byte, 1);  /* 启动逐字节中断接收 */
}

/* ---- UART 接收完成回调: 把字节喂进解析器, 再续收 ---- */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart) {
    if (huart->Instance == LINK_UART.Instance) {
        fl_frame_t f;
        if (fl_parser_push(&g_parser, g_rx_byte, &f)) handle_frame(&f);
        HAL_UART_Receive_IT(&LINK_UART, &g_rx_byte, 1);
    }
}

/* ---- 在主循环按 g_telem_hz 调用 (用 HAL_GetTick 节流) ---- */
void foclink_telemetry_tick(void) {
    static uint32_t last = 0;
    uint32_t now = HAL_GetTick();
    if (g_telem_hz == 0 || (now - last) < (uint32_t)(1000 / g_telem_hz)) return;
    last = now;

    float ang = foc_get_angle();
    float el = fmodf(ang * POLE_PAIRS, 2.0f * 3.14159265f);
    if (el < 0) el += 2.0f * 3.14159265f;

    fl_telemetry_t t = {0};
    t.t_ms = now;
    t.angle = ang; t.angle_el = el;
    t.velocity = foc_get_velocity(); t.target = g_target;
    t.iq = foc_get_iq(); t.id = foc_get_id();
    t.v_bus = 24.0f; t.temperature = 30.0f;
    t.mode = g_mode; t.flags = g_enabled ? FL_FLAG_ENABLED : 0;

    uint8_t buf[FL_MAX_FRAME];
    link_write(buf, fl_encode_telemetry(buf, sizeof(buf), &t));
}
