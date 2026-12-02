/*
 * foc_link.h  --  FOC 上位机 <-> 单片机 通信协议 (单一事实来源)
 *
 * 这份文件同时被 PC 端上位机 (Qt) 和单片机固件 (ESP32/STM32) 编译，
 * 保证两端的线协议永不漂移。纯 C99，无动态内存、无浮点格式假设之外的依赖，
 * 适合在 UART 中断/轮询里逐字节喂入解析器。
 *
 * 帧格式 (双向一致，全部小端 little-endian):
 *   +------+------+-----+------+---------+-----------------+--------+
 *   | 0xAA | 0x55 | VER | TYPE | LEN(2)  | PAYLOAD(LEN)    | CRC(2) |
 *   +------+------+-----+------+---------+-----------------+--------+
 *   SOF   : 0xAA 0x55
 *   VER   : 协议版本 (FL_PROTO_VERSION)
 *   TYPE  : 消息类型 (见 fl_msg_type)
 *   LEN   : payload 字节数, uint16 小端
 *   CRC   : CRC16-CCITT (poly=0x1021, init=0xFFFF), 覆盖 VER..PAYLOAD 末字节, uint16 小端
 *
 * float 均为 IEEE-754 32 位小端 (ESP32/STM32/x86 皆满足)。
 * 详见 docs/protocol.md。
 *
 * License: MIT
 */
#ifndef FOC_LINK_H
#define FOC_LINK_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FL_PROTO_VERSION   1u
#define FL_SOF0            0xAAu
#define FL_SOF1            0x55u

/* payload 上限 (PARAMS/LOG 最大约 66 字节，取 256 留足余量) */
#define FL_MAX_PAYLOAD     256
/* 一帧最大总长度: 2(SOF)+1(VER)+1(TYPE)+2(LEN)+payload+2(CRC) */
#define FL_MAX_FRAME       (8 + FL_MAX_PAYLOAD)

/* ---- 消息类型 ------------------------------------------------------------ */
/* 0x01..0x3F : PC -> MCU (命令)   0x80..0xBF : MCU -> PC (遥测/响应) */
typedef enum {
    FL_MSG_PING            = 0x01, /* payload: u32 token           */
    FL_MSG_SET_MODE        = 0x02, /* payload: u8 mode             */
    FL_MSG_SET_TARGET      = 0x03, /* payload: f32 target          */
    FL_MSG_SET_PID         = 0x04, /* payload: u8 loop + 5*f32     */
    FL_MSG_STOP            = 0x05, /* payload: (空) 立即停机         */
    FL_MSG_ENABLE          = 0x06, /* payload: u8 (0/1) 使能驱动器   */
    FL_MSG_SET_TELEM_RATE  = 0x07, /* payload: u16 Hz              */
    FL_MSG_REQUEST_PARAMS  = 0x08, /* payload: (空) 请求回传参数     */
    FL_MSG_TEXT            = 0x09, /* payload: utf8 文本(透传,可选)  */

    FL_MSG_PONG            = 0x81, /* payload: u32 token           */
    FL_MSG_TELEMETRY       = 0x82, /* payload: fl_telemetry_t      */
    FL_MSG_PARAMS          = 0x83, /* payload: fl_params_t         */
    FL_MSG_LOG             = 0x84, /* payload: u8 level + utf8 文本 */
    FL_MSG_ACK             = 0x85, /* payload: u8 acked_type       */
    FL_MSG_NACK            = 0x86  /* payload: u8 type + u8 reason  */
} fl_msg_type;

/* ---- 控制模式 ------------------------------------------------------------ */
typedef enum {
    FL_MODE_IDLE     = 0, /* 停机 / 驱动器失能 */
    FL_MODE_TORQUE   = 1, /* 力矩(电流)环: target = 目标 Iq(A) 或电压 */
    FL_MODE_VELOCITY = 2, /* 速度环:       target = 目标速度 rad/s    */
    FL_MODE_POSITION = 3  /* 位置环:       target = 目标角度 rad       */
} fl_mode;

/* ---- PID 环路编号 -------------------------------------------------------- */
typedef enum {
    FL_LOOP_CURRENT  = 0,
    FL_LOOP_VELOCITY = 1,
    FL_LOOP_POSITION = 2,
    FL_LOOP_COUNT    = 3
} fl_loop;

/* ---- 遥测标志位 (fl_telemetry_t.flags 位掩码) ---------------------------- */
#define FL_FLAG_ENABLED      (1u << 0) /* 驱动器已使能 */
#define FL_FLAG_OVERCURRENT  (1u << 1)
#define FL_FLAG_OVERTEMP     (1u << 2)
#define FL_FLAG_UNDERVOLT    (1u << 3)
#define FL_FLAG_OVERVOLT     (1u << 4)
#define FL_FLAG_FAULT        (1u << 5) /* 其它/综合故障 */

/* ---- NACK 原因 ----------------------------------------------------------- */
typedef enum {
    FL_NACK_BAD_PAYLOAD = 1,
    FL_NACK_BAD_MODE    = 2,
    FL_NACK_BAD_LOOP    = 3,
    FL_NACK_BUSY        = 4,
    FL_NACK_UNSUPPORTED = 5
} fl_nack_reason;

/* ---- 数据结构 ------------------------------------------------------------ */
/* 遥测 (MCU -> PC)。payload 为 50 字节固定布局，顺序即序列化顺序。 */
typedef struct {
    uint32_t t_ms;        /* 单片机时间戳(毫秒)       */
    float    angle;       /* 机械角 rad (连续/未卷绕) */
    float    angle_el;    /* 电角 rad [0,2π)          */
    float    velocity;    /* 速度 rad/s               */
    float    target;      /* 当前设定值               */
    float    iq;          /* q 轴电流 A               */
    float    id;          /* d 轴电流 A               */
    float    uq;          /* q 轴电压 V               */
    float    ud;          /* d 轴电压 V               */
    float    v_bus;       /* 母线电压 V               */
    float    i_bus;       /* 母线电流 A               */
    float    temperature; /* 温度 °C                  */
    uint8_t  mode;        /* fl_mode                  */
    uint8_t  flags;       /* FL_FLAG_*                */
} fl_telemetry_t;

typedef struct {
    float kp, ki, kd;
    float out_limit;    /* 输出限幅 */
    float integ_limit;  /* 积分限幅 (抗饱和) */
} fl_pid_t;

/* 参数回传 (MCU -> PC)。 */
typedef struct {
    uint8_t   pole_pairs;      /* 极对数 */
    float     v_bus_nominal;   /* 额定母线电压(用于仪表量程) */
    float     velocity_limit;  /* rad/s */
    float     voltage_limit;   /* V */
    uint8_t   mode;            /* 当前模式 */
    fl_pid_t  pid[FL_LOOP_COUNT];
} fl_params_t;

/* 解析出的通用帧 */
typedef struct {
    uint8_t  type;
    uint16_t len;
    uint8_t  payload[FL_MAX_PAYLOAD];
} fl_frame_t;

/* 流式解析器状态 */
typedef struct {
    uint8_t  state;
    uint16_t len;      /* 期望 payload 长度 */
    uint16_t idx;      /* 已收字节计数       */
    uint8_t  buf[4 + FL_MAX_PAYLOAD]; /* VER,TYPE,LENlo,LENhi,payload... 用于算CRC */
    uint16_t crc_rx;   /* 收到的CRC */
    uint32_t err_crc;  /* CRC 错误计数(诊断) */
    uint32_t err_len;  /* 超长丢弃计数        */
} fl_parser_t;

/* ---- CRC ----------------------------------------------------------------- */
uint16_t fl_crc16(const uint8_t *data, size_t len);

/* ---- 通用编码: 把 (type,payload) 包成完整帧写入 out, 返回总长度或 -1 ----- */
int fl_encode(uint8_t type, const uint8_t *payload, uint16_t payload_len,
              uint8_t *out, int out_cap);

/* ---- 类型化编码助手 (返回帧总长度, 失败返回 -1) ------------------------- */
int fl_encode_ping(uint8_t *out, int cap, uint32_t token);
int fl_encode_set_mode(uint8_t *out, int cap, uint8_t mode);
int fl_encode_set_target(uint8_t *out, int cap, float target);
int fl_encode_set_pid(uint8_t *out, int cap, uint8_t loop,
                      float kp, float ki, float kd,
                      float out_limit, float integ_limit);
int fl_encode_stop(uint8_t *out, int cap);
int fl_encode_enable(uint8_t *out, int cap, uint8_t on);
int fl_encode_set_telem_rate(uint8_t *out, int cap, uint16_t hz);
int fl_encode_request_params(uint8_t *out, int cap);
int fl_encode_text(uint8_t *out, int cap, const char *text);

int fl_encode_pong(uint8_t *out, int cap, uint32_t token);
int fl_encode_telemetry(uint8_t *out, int cap, const fl_telemetry_t *t);
int fl_encode_params(uint8_t *out, int cap, const fl_params_t *p);
int fl_encode_log(uint8_t *out, int cap, uint8_t level, const char *text);
int fl_encode_ack(uint8_t *out, int cap, uint8_t acked_type);
int fl_encode_nack(uint8_t *out, int cap, uint8_t type, uint8_t reason);

/* ---- 流式解码 ------------------------------------------------------------ */
void fl_parser_init(fl_parser_t *p);
/* 喂入一个字节; 收齐并校验通过一帧时返回 1 并填充 *out, 否则返回 0 */
int  fl_parser_push(fl_parser_t *p, uint8_t byte, fl_frame_t *out);

/* ---- 类型化解码 (从已校验的帧 payload 还原结构, 成功返回 0) ------------- */
int fl_decode_telemetry(const fl_frame_t *f, fl_telemetry_t *out);
int fl_decode_params(const fl_frame_t *f, fl_params_t *out);
int fl_decode_set_mode(const fl_frame_t *f, uint8_t *mode);
int fl_decode_set_target(const fl_frame_t *f, float *target);
int fl_decode_set_pid(const fl_frame_t *f, uint8_t *loop, fl_pid_t *pid);
int fl_decode_enable(const fl_frame_t *f, uint8_t *on);
int fl_decode_set_telem_rate(const fl_frame_t *f, uint16_t *hz);
int fl_decode_u32(const fl_frame_t *f, uint32_t *v);      /* PING/PONG token */
int fl_decode_ack(const fl_frame_t *f, uint8_t *type);
int fl_decode_nack(const fl_frame_t *f, uint8_t *type, uint8_t *reason);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* FOC_LINK_H */
