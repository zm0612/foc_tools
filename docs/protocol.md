# FOC-Link 通信协议规范 (v1)

上位机 (`foc-tools`) 与单片机 (ESP32 / STM32) 之间的通信协议。
PC 端与固件端共用同一份编解码实现 `firmware_reference/foc_link.{h,c}`，
保证两端永不漂移。

- 传输层：串口 (UART/USB-CDC) **或** WiFi (TCP)，协议内容完全一致。
- 字节序：**小端 (little-endian)**。`float` 为 IEEE-754 32 位小端。
- 适配：ESP32 / STM32 / x86 均为小端，直接通用。

---

## 1. 帧格式（双向一致）

```
+------+------+-----+------+--------+--------------+--------+
| 0xAA | 0x55 | VER | TYPE | LEN(2) | PAYLOAD(LEN) | CRC(2) |
+------+------+-----+------+--------+--------------+--------+
```

| 字段    | 字节 | 说明                                                |
|---------|------|-----------------------------------------------------|
| SOF     | 2    | 固定 `0xAA 0x55` 帧起始                              |
| VER     | 1    | 协议版本，当前 `0x01`                               |
| TYPE    | 1    | 消息类型（见下）                                    |
| LEN     | 2    | PAYLOAD 字节数，uint16 小端                          |
| PAYLOAD | LEN  | 载荷                                                |
| CRC     | 2    | CRC16-CCITT，uint16 小端                             |

- **CRC 覆盖范围**：`VER` 到 `PAYLOAD` 最后一个字节（即不含 SOF、不含 CRC 自身）。
- **CRC 算法**：CRC-16/CCITT-FALSE，`poly=0x1021`，`init=0xFFFF`，无输入/输出反转。
  - 校验向量：`crc16("123456789") == 0x29B1`。
- `LEN` 上限 `FL_MAX_PAYLOAD = 256`；解析器收到超限长度会丢弃并重新寻找帧头。

---

## 2. 消息类型

### 2.1 PC → MCU（命令，`0x01`–`0x3F`）

| 值    | 名称                 | PAYLOAD                                           |
|-------|----------------------|--------------------------------------------------|
| 0x01  | PING                 | `u32 token`                                       |
| 0x02  | SET_MODE             | `u8 mode`（见模式表）                             |
| 0x03  | SET_TARGET           | `f32 target`（含义随当前模式）                    |
| 0x04  | SET_PID              | `u8 loop` + `f32 kp,ki,kd,out_limit,integ_limit` |
| 0x05  | STOP                 | （空）立即停机                                    |
| 0x06  | ENABLE               | `u8 on`（0=失能 1=使能）                          |
| 0x07  | SET_TELEM_RATE       | `u16 hz`（遥测发送频率，0=停止）                  |
| 0x08  | REQUEST_PARAMS       | （空）请求回传当前参数                            |
| 0x09  | TEXT                 | `utf8[]`（透传文本，预留给自定义/调试）           |

### 2.2 MCU → PC（遥测/响应，`0x80`–`0xBF`）

| 值    | 名称        | PAYLOAD                                   |
|-------|-------------|-------------------------------------------|
| 0x81  | PONG        | `u32 token`（回显 PING 的 token，测延迟）  |
| 0x82  | TELEMETRY   | 见 §3（50 字节定长）                       |
| 0x83  | PARAMS      | 见 §4                                      |
| 0x84  | LOG         | `u8 level` + `utf8[]`                      |
| 0x85  | ACK         | `u8 acked_type`                           |
| 0x86  | NACK        | `u8 type` + `u8 reason`                   |

---

## 3. TELEMETRY (0x82) 载荷布局（50 字节）

| 偏移 | 类型 | 字段         | 单位/说明                    |
|------|------|--------------|------------------------------|
| 0    | u32  | t_ms         | 单片机时间戳（毫秒）         |
| 4    | f32  | angle        | 机械角，rad，连续（未卷绕）  |
| 8    | f32  | angle_el     | 电角，rad，[0, 2π)           |
| 12   | f32  | velocity     | 速度，rad/s                  |
| 16   | f32  | target       | 当前设定值                   |
| 20   | f32  | iq           | q 轴电流，A                  |
| 24   | f32  | id           | d 轴电流，A                  |
| 28   | f32  | uq           | q 轴电压，V                  |
| 32   | f32  | ud           | d 轴电压，V                  |
| 36   | f32  | v_bus        | 母线电压，V                  |
| 40   | f32  | i_bus        | 母线电流，A                  |
| 44   | f32  | temperature  | 温度，°C                     |
| 48   | u8   | mode         | 当前模式（见模式表）         |
| 49   | u8   | flags        | 状态标志位（见标志表）       |

> 上位机的 FOC 仪表盘用 `angle_el` 画定子磁场方向，用 `angle` 画转子/仪表。
> 若固件只算了 `iq/id`，上位机会用逆 Park/Clarke + `angle_el` 反推三相电流用于可视化。

---

## 4. PARAMS (0x83) 载荷布局

| 偏移 | 类型 | 字段            | 说明                        |
|------|------|-----------------|-----------------------------|
| 0    | u8   | pole_pairs      | 极对数                      |
| 1    | f32  | v_bus_nominal   | 额定母线电压（仪表量程）    |
| 5    | f32  | velocity_limit  | 速度上限 rad/s              |
| 9    | f32  | voltage_limit   | 电压上限 V                  |
| 13   | u8   | mode            | 当前模式                    |
| 14   | —    | pid[3]          | 3 个环，每环 5×f32（见下）  |

每个 `pid[i]`（i = 0 电流环, 1 速度环, 2 位置环）：`f32 kp, ki, kd, out_limit, integ_limit`。
总长度 = 14 + 3×20 = **74 字节**。

---

## 5. 枚举

### 模式 (mode)

| 值 | 名称     | SET_TARGET 的含义      |
|----|----------|------------------------|
| 0  | IDLE     | 停机 / 驱动器失能      |
| 1  | TORQUE   | 目标 Iq（A）或电压     |
| 2  | VELOCITY | 目标速度（rad/s）      |
| 3  | POSITION | 目标角度（rad）        |

### PID 环路 (loop)

| 值 | 名称     |
|----|----------|
| 0  | CURRENT  |
| 1  | VELOCITY |
| 2  | POSITION |

### 标志位 (flags, 位掩码)

| 位    | 名称         |
|-------|--------------|
| bit0  | ENABLED      |
| bit1  | OVERCURRENT  |
| bit2  | OVERTEMP     |
| bit3  | UNDERVOLT    |
| bit4  | OVERVOLT     |
| bit5  | FAULT        |

### NACK 原因 (reason)

| 值 | 名称         |
|----|--------------|
| 1  | BAD_PAYLOAD  |
| 2  | BAD_MODE     |
| 3  | BAD_LOOP     |
| 4  | BUSY         |
| 5  | UNSUPPORTED  |

---

## 6. 单位约定

- **线上一律 SI**：角度 rad、速度 rad/s。
- 界面可切换显示为 deg、RPM（`RPM = rad/s × 60 / 2π`）。

---

## 7. 固件端接入（最小用法）

```c
#include "foc_link.h"

static fl_parser_t g_parser;

void setup_link(void) { fl_parser_init(&g_parser); }

// 在 UART 接收中断/轮询里逐字节喂入
void on_uart_byte(uint8_t b) {
    fl_frame_t f;
    if (fl_parser_push(&g_parser, b, &f)) {
        switch (f.type) {
        case FL_MSG_SET_TARGET: { float t; fl_decode_set_target(&f, &t); /* ... */ } break;
        case FL_MSG_SET_MODE:   { uint8_t m; fl_decode_set_mode(&f, &m); /* ... */ } break;
        // ... 其余命令
        }
    }
}

// 定时(如 1kHz)上报遥测
void send_telemetry(void) {
    fl_telemetry_t t = { /* 填入 angle / velocity / iq ... */ };
    uint8_t buf[FL_MAX_FRAME];
    int n = fl_encode_telemetry(buf, sizeof(buf), &t);
    uart_write(buf, n);   // 或 tcp_send(buf, n)
}
```

完整可运行示例见 `firmware_reference/esp32_arduino_example/` 与 `firmware_reference/stm32_hal_example/`。
