/*
 * foc_link.c  --  FOC 通信协议编解码实现 (纯 C99)
 * 见 foc_link.h。License: MIT
 */
#include "foc_link.h"
#include <string.h>

/* ========================= 小端读写助手 ============================ */
static void le_put_u16(uint8_t *b, uint16_t v) {
    b[0] = (uint8_t)(v & 0xFF);
    b[1] = (uint8_t)((v >> 8) & 0xFF);
}
static void le_put_u32(uint8_t *b, uint32_t v) {
    b[0] = (uint8_t)(v & 0xFF);
    b[1] = (uint8_t)((v >> 8) & 0xFF);
    b[2] = (uint8_t)((v >> 16) & 0xFF);
    b[3] = (uint8_t)((v >> 24) & 0xFF);
}
static void le_put_f32(uint8_t *b, float f) {
    uint32_t u;
    memcpy(&u, &f, 4);   /* 复制位模式, 不做数值转换 */
    le_put_u32(b, u);
}
static uint16_t le_get_u16(const uint8_t *b) {
    return (uint16_t)(b[0] | ((uint16_t)b[1] << 8));
}
static uint32_t le_get_u32(const uint8_t *b) {
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) |
           ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}
static float le_get_f32(const uint8_t *b) {
    uint32_t u = le_get_u32(b);
    float f;
    memcpy(&f, &u, 4);
    return f;
}

/* ========================= CRC16-CCITT ============================ */
uint16_t fl_crc16(const uint8_t *data, size_t len) {
    uint16_t crc = 0xFFFF;
    size_t i;
    int b;
    for (i = 0; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (b = 0; b < 8; b++) {
            if (crc & 0x8000) crc = (uint16_t)((crc << 1) ^ 0x1021);
            else              crc = (uint16_t)(crc << 1);
        }
    }
    return crc;
}

/* ========================= 通用编码 ============================ */
int fl_encode(uint8_t type, const uint8_t *payload, uint16_t payload_len,
              uint8_t *out, int out_cap) {
    int total = 8 + (int)payload_len; /* SOF2+VER+TYPE+LEN2+payload+CRC2 */
    uint16_t crc;
    if (payload_len > FL_MAX_PAYLOAD) return -1;
    if (out == NULL || out_cap < total) return -1;

    out[0] = FL_SOF0;
    out[1] = FL_SOF1;
    out[2] = (uint8_t)FL_PROTO_VERSION;
    out[3] = type;
    le_put_u16(&out[4], payload_len);
    if (payload_len && payload) memcpy(&out[6], payload, payload_len);

    /* CRC 覆盖 VER..payload 末字节, 即 out[2 .. 6+len-1] */
    crc = fl_crc16(&out[2], (size_t)(4 + payload_len));
    le_put_u16(&out[6 + payload_len], crc);
    return total;
}

/* ---- PC -> MCU ---- */
int fl_encode_ping(uint8_t *out, int cap, uint32_t token) {
    uint8_t p[4];
    le_put_u32(p, token);
    return fl_encode(FL_MSG_PING, p, 4, out, cap);
}
int fl_encode_set_mode(uint8_t *out, int cap, uint8_t mode) {
    return fl_encode(FL_MSG_SET_MODE, &mode, 1, out, cap);
}
int fl_encode_set_target(uint8_t *out, int cap, float target) {
    uint8_t p[4];
    le_put_f32(p, target);
    return fl_encode(FL_MSG_SET_TARGET, p, 4, out, cap);
}
int fl_encode_set_pid(uint8_t *out, int cap, uint8_t loop,
                      float kp, float ki, float kd,
                      float out_limit, float integ_limit) {
    uint8_t p[1 + 5 * 4];
    p[0] = loop;
    le_put_f32(&p[1],  kp);
    le_put_f32(&p[5],  ki);
    le_put_f32(&p[9],  kd);
    le_put_f32(&p[13], out_limit);
    le_put_f32(&p[17], integ_limit);
    return fl_encode(FL_MSG_SET_PID, p, sizeof(p), out, cap);
}
int fl_encode_stop(uint8_t *out, int cap) {
    return fl_encode(FL_MSG_STOP, NULL, 0, out, cap);
}
int fl_encode_enable(uint8_t *out, int cap, uint8_t on) {
    uint8_t v = on ? 1u : 0u;
    return fl_encode(FL_MSG_ENABLE, &v, 1, out, cap);
}
int fl_encode_set_telem_rate(uint8_t *out, int cap, uint16_t hz) {
    uint8_t p[2];
    le_put_u16(p, hz);
    return fl_encode(FL_MSG_SET_TELEM_RATE, p, 2, out, cap);
}
int fl_encode_request_params(uint8_t *out, int cap) {
    return fl_encode(FL_MSG_REQUEST_PARAMS, NULL, 0, out, cap);
}
int fl_encode_text(uint8_t *out, int cap, const char *text) {
    uint16_t n = text ? (uint16_t)strlen(text) : 0;
    if (n > FL_MAX_PAYLOAD) n = FL_MAX_PAYLOAD;
    return fl_encode(FL_MSG_TEXT, (const uint8_t *)text, n, out, cap);
}

/* ---- MCU -> PC ---- */
int fl_encode_pong(uint8_t *out, int cap, uint32_t token) {
    uint8_t p[4];
    le_put_u32(p, token);
    return fl_encode(FL_MSG_PONG, p, 4, out, cap);
}
int fl_encode_telemetry(uint8_t *out, int cap, const fl_telemetry_t *t) {
    uint8_t p[50];
    le_put_u32(&p[0],  t->t_ms);
    le_put_f32(&p[4],  t->angle);
    le_put_f32(&p[8],  t->angle_el);
    le_put_f32(&p[12], t->velocity);
    le_put_f32(&p[16], t->target);
    le_put_f32(&p[20], t->iq);
    le_put_f32(&p[24], t->id);
    le_put_f32(&p[28], t->uq);
    le_put_f32(&p[32], t->ud);
    le_put_f32(&p[36], t->v_bus);
    le_put_f32(&p[40], t->i_bus);
    le_put_f32(&p[44], t->temperature);
    p[48] = t->mode;
    p[49] = t->flags;
    return fl_encode(FL_MSG_TELEMETRY, p, sizeof(p), out, cap);
}
int fl_encode_params(uint8_t *out, int cap, const fl_params_t *p) {
    uint8_t b[1 + 4 + 4 + 4 + 1 + FL_LOOP_COUNT * 5 * 4];
    int off = 0, i;
    b[off++] = p->pole_pairs;
    le_put_f32(&b[off], p->v_bus_nominal);  off += 4;
    le_put_f32(&b[off], p->velocity_limit); off += 4;
    le_put_f32(&b[off], p->voltage_limit);  off += 4;
    b[off++] = p->mode;
    for (i = 0; i < FL_LOOP_COUNT; i++) {
        le_put_f32(&b[off], p->pid[i].kp);          off += 4;
        le_put_f32(&b[off], p->pid[i].ki);          off += 4;
        le_put_f32(&b[off], p->pid[i].kd);          off += 4;
        le_put_f32(&b[off], p->pid[i].out_limit);   off += 4;
        le_put_f32(&b[off], p->pid[i].integ_limit); off += 4;
    }
    return fl_encode(FL_MSG_PARAMS, b, (uint16_t)off, out, cap);
}
int fl_encode_log(uint8_t *out, int cap, uint8_t level, const char *text) {
    uint8_t b[FL_MAX_PAYLOAD];
    uint16_t n = text ? (uint16_t)strlen(text) : 0;
    if (n > FL_MAX_PAYLOAD - 1) n = FL_MAX_PAYLOAD - 1;
    b[0] = level;
    if (n) memcpy(&b[1], text, n);
    return fl_encode(FL_MSG_LOG, b, (uint16_t)(n + 1), out, cap);
}
int fl_encode_ack(uint8_t *out, int cap, uint8_t acked_type) {
    return fl_encode(FL_MSG_ACK, &acked_type, 1, out, cap);
}
int fl_encode_nack(uint8_t *out, int cap, uint8_t type, uint8_t reason) {
    uint8_t p[2];
    p[0] = type;
    p[1] = reason;
    return fl_encode(FL_MSG_NACK, p, 2, out, cap);
}

/* ========================= 流式解码 ============================ */
enum {
    S_SOF0 = 0, S_SOF1, S_VER, S_TYPE, S_LEN_LO, S_LEN_HI,
    S_PAYLOAD, S_CRC_LO, S_CRC_HI
};

void fl_parser_init(fl_parser_t *p) {
    memset(p, 0, sizeof(*p));
    p->state = S_SOF0;
}

int fl_parser_push(fl_parser_t *p, uint8_t byte, fl_frame_t *out) {
    switch (p->state) {
    case S_SOF0:
        if (byte == FL_SOF0) p->state = S_SOF1;
        break;
    case S_SOF1:
        if (byte == FL_SOF1)      p->state = S_VER;
        else if (byte == FL_SOF0) p->state = S_SOF1; /* 容忍 AA AA 55 */
        else                      p->state = S_SOF0;
        break;
    case S_VER:
        /* 版本不匹配也继续解析(便于诊断), 仅记入 buf 供 CRC */
        p->buf[0] = byte;
        p->idx = 1;
        p->state = S_TYPE;
        break;
    case S_TYPE:
        p->buf[1] = byte;
        p->state = S_LEN_LO;
        break;
    case S_LEN_LO:
        p->buf[2] = byte;
        p->state = S_LEN_HI;
        break;
    case S_LEN_HI:
        p->buf[3] = byte;
        p->len = le_get_u16(&p->buf[2]);
        if (p->len > FL_MAX_PAYLOAD) {  /* 超长: 丢弃, 重新找同步头 */
            p->err_len++;
            p->state = S_SOF0;
            break;
        }
        p->idx = 4;
        p->state = (p->len == 0) ? S_CRC_LO : S_PAYLOAD;
        break;
    case S_PAYLOAD:
        p->buf[p->idx++] = byte;
        if (p->idx >= (uint16_t)(4 + p->len)) p->state = S_CRC_LO;
        break;
    case S_CRC_LO:
        p->crc_rx = byte;
        p->state = S_CRC_HI;
        break;
    case S_CRC_HI:
        p->crc_rx |= (uint16_t)byte << 8;
        p->state = S_SOF0;
        {
            uint16_t calc = fl_crc16(p->buf, (size_t)(4 + p->len));
            if (calc == p->crc_rx) {
                out->type = p->buf[1];
                out->len  = p->len;
                if (p->len) memcpy(out->payload, &p->buf[4], p->len);
                return 1;  /* 一帧完成 */
            }
            p->err_crc++;  /* CRC 失败: 丢弃该帧 */
        }
        break;
    default:
        p->state = S_SOF0;
        break;
    }
    return 0;
}

/* ========================= 类型化解码 ============================ */
int fl_decode_telemetry(const fl_frame_t *f, fl_telemetry_t *out) {
    if (f->type != FL_MSG_TELEMETRY || f->len != 50) return -1;
    out->t_ms        = le_get_u32(&f->payload[0]);
    out->angle       = le_get_f32(&f->payload[4]);
    out->angle_el    = le_get_f32(&f->payload[8]);
    out->velocity    = le_get_f32(&f->payload[12]);
    out->target      = le_get_f32(&f->payload[16]);
    out->iq          = le_get_f32(&f->payload[20]);
    out->id          = le_get_f32(&f->payload[24]);
    out->uq          = le_get_f32(&f->payload[28]);
    out->ud          = le_get_f32(&f->payload[32]);
    out->v_bus       = le_get_f32(&f->payload[36]);
    out->i_bus       = le_get_f32(&f->payload[40]);
    out->temperature = le_get_f32(&f->payload[44]);
    out->mode        = f->payload[48];
    out->flags       = f->payload[49];
    return 0;
}
int fl_decode_params(const fl_frame_t *f, fl_params_t *out) {
    int off = 0, i;
    if (f->type != FL_MSG_PARAMS) return -1;
    if (f->len != (uint16_t)(1 + 4 + 4 + 4 + 1 + FL_LOOP_COUNT * 5 * 4)) return -1;
    out->pole_pairs     = f->payload[off++];
    out->v_bus_nominal  = le_get_f32(&f->payload[off]); off += 4;
    out->velocity_limit = le_get_f32(&f->payload[off]); off += 4;
    out->voltage_limit  = le_get_f32(&f->payload[off]); off += 4;
    out->mode           = f->payload[off++];
    for (i = 0; i < FL_LOOP_COUNT; i++) {
        out->pid[i].kp          = le_get_f32(&f->payload[off]); off += 4;
        out->pid[i].ki          = le_get_f32(&f->payload[off]); off += 4;
        out->pid[i].kd          = le_get_f32(&f->payload[off]); off += 4;
        out->pid[i].out_limit   = le_get_f32(&f->payload[off]); off += 4;
        out->pid[i].integ_limit = le_get_f32(&f->payload[off]); off += 4;
    }
    return 0;
}
int fl_decode_set_mode(const fl_frame_t *f, uint8_t *mode) {
    if (f->type != FL_MSG_SET_MODE || f->len != 1) return -1;
    *mode = f->payload[0];
    return 0;
}
int fl_decode_set_target(const fl_frame_t *f, float *target) {
    if (f->type != FL_MSG_SET_TARGET || f->len != 4) return -1;
    *target = le_get_f32(&f->payload[0]);
    return 0;
}
int fl_decode_set_pid(const fl_frame_t *f, uint8_t *loop, fl_pid_t *pid) {
    if (f->type != FL_MSG_SET_PID || f->len != 1 + 5 * 4) return -1;
    *loop = f->payload[0];
    pid->kp          = le_get_f32(&f->payload[1]);
    pid->ki          = le_get_f32(&f->payload[5]);
    pid->kd          = le_get_f32(&f->payload[9]);
    pid->out_limit   = le_get_f32(&f->payload[13]);
    pid->integ_limit = le_get_f32(&f->payload[17]);
    return 0;
}
int fl_decode_enable(const fl_frame_t *f, uint8_t *on) {
    if (f->type != FL_MSG_ENABLE || f->len != 1) return -1;
    *on = f->payload[0];
    return 0;
}
int fl_decode_set_telem_rate(const fl_frame_t *f, uint16_t *hz) {
    if (f->type != FL_MSG_SET_TELEM_RATE || f->len != 2) return -1;
    *hz = le_get_u16(&f->payload[0]);
    return 0;
}
int fl_decode_u32(const fl_frame_t *f, uint32_t *v) {
    if (f->len != 4) return -1;
    *v = le_get_u32(&f->payload[0]);
    return 0;
}
int fl_decode_ack(const fl_frame_t *f, uint8_t *type) {
    if (f->type != FL_MSG_ACK || f->len != 1) return -1;
    *type = f->payload[0];
    return 0;
}
int fl_decode_nack(const fl_frame_t *f, uint8_t *type, uint8_t *reason) {
    if (f->type != FL_MSG_NACK || f->len != 2) return -1;
    *type   = f->payload[0];
    *reason = f->payload[1];
    return 0;
}
