# 参考固件 (单片机端)

上位机 `foc-tools` 与单片机通过 `foc_link` 协议通信。本目录给出两端共用的
编解码源码与接入示例。

## 文件

| 路径                               | 说明                                                   |
|------------------------------------|--------------------------------------------------------|
| `foc_link.h` / `foc_link.c`        | **两端共用**的协议编解码 (纯 C99, 无动态内存)。拷到固件工程里编译即可。 |
| `esp32_arduino_example/`           | ESP32 Arduino 完整示例: 串口 + WiFi(TCP), 含内置仿真, 裸板即可联调。 |
| `stm32_hal_example/`               | STM32 HAL 接入片段: UART 中断喂解析器 + 定时上报遥测。   |

> `foc_link.c/.h` 与上位机用的是**同一份文件**(上位机 CMake 直接编译本目录的
> `foc_link.c`)，因此两端协议永不漂移。

## 快速联调（无真实电机）

### 方式一：ESP32 裸板
1. 把 `foc_link.h`、`foc_link.c` 复制到 `esp32_arduino_example/` 目录（与 `.ino` 同级）。
2. Arduino IDE 打开 `esp32_arduino_example.ino`，上传到 ESP32。
3. 上位机选“串口”，波特率 `921600`，连接即可看到内置仿真电机转动。
4. 想用 WiFi：把 `.ino` 顶部 `USE_WIFI` 改为 `1`，填好 SSID/密码；上位机选 TCP，连 `ESP32-IP:5555`。

### 方式二：完全不用硬件
上位机自带仿真器，直接：
```bash
foc-tools --simulate            # 进程内仿真
foc-tools --simulate --tcp 5555 # 仿真器起 TCP 服务端, 另开一个 foc-tools 连它
```

## 接真实电机

把 ESP32 示例里标 `>>> REAL FOC` 的极简仿真替换成你的 FOC（如 SimpleFOC 的
`motor.loopFOC()` / `motor.move()` 与编码器读数）；STM32 示例里实现 `foc_get_*` /
`foc_set_*` 这些 `extern` 接口即可。协议字段含义见 `../docs/protocol.md`。
