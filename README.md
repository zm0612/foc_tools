# FOC 电机上位机 (foc-tools)

一个运行在 **Ubuntu 24.04 / 26.04** 上的 C++/Qt6 上位机工具，用来**控制**和**可视化**基于单片机（ESP32 / STM32）的 **FOC 无刷电机**。串口或 WiFi(TCP) 通信，自带 2D FOC 仪表盘、实时曲线和 PID 调参（含阶跃响应分析）。

![gui](./docs/gui.png)

## 功能

**控制**
- 四种模式：停机 / 力矩 / 速度 / 位置
- 正转 / 反转 / 停止、使能、**大红急停**
- 转到指定角度、按指定转速旋转、目标值滑杆 + 数字输入

**可视化**
- **2D FOC 仪表盘**（电角矢量视图）：转子磁极、三相定子电流着色、合成电流矢量、d/q 轴、机械角，平滑动画
- 圆形仪表：转速 / 角度 / 温度（带目标标记与告警区）
- 实时多曲线（QtCharts）：实测 vs 目标，看超调/调节时间，可暂停/缩放/导出 CSV

**PID 调试**
- 电流 / 速度 / 位置三环 Kp/Ki/Kd + 限幅，实时下发
- **阶跃响应测试**：自动测 上升时间 / 超调 / 调节时间 / 稳态误差
- PID 方案 JSON 存取

**其它**
- 串口 + WiFi(TCP) 双通道，统一抽象层
- 连接状态 / 遥测速率 / 延迟、故障标志解码、掉线看门狗
- 遥测录制为 CSV、窗口布局记忆
- **内置电机仿真器**：无硬件也能完整演示
- 报文/日志控制台（可切 Hex、发自定义命令）

> **界面每个按钮/控件的作用与用法**：见 [`docs/usage.md`](docs/usage.md)。

## 快速开始（Docker，推荐）

本机无需安装 Qt6，全部在容器内完成（镜像基于 ubuntu:24.04，构建产物在 24.04/26.04 均可运行）。

```bash
# 构建
./scripts/docker-build.sh

# 跑单元/集成测试 (无头 offscreen)
./scripts/docker-test.sh

# 打成 .deb (产物在 dist/)
./scripts/docker-package.sh

# 在本机桌面看 GUI (X11/XWayland 转发, 默认接内置仿真器)
./scripts/run-gui-x11.sh
```

> `run-gui-x11.sh` 会 `xhost +local:root` 放行本机容器访问 X 服务器。
> Ubuntu 26 默认 Wayland 下走 XWayland，一般可用；若纯 Wayland 无 XWayland，建议改用下面的本机原生构建。

### 在 Docker 里读宿主机的 USB 串口

`run-gui-x11.sh` 会把宿主机的整个 `/dev` 挂进容器（支持**运行中热插拔**），并用 `--device-cgroup-rule`
放开 `ttyUSB/ttyACM/ttyS/ttyTHS` 这些串口主设备号，再带上 `dialout` / `tty` / `uucp` 组的 GID（`--group-add`）。
原因是容器以你的 UID/GID 运行、默认只带主组，而串口设备通常属 `dialout` 组，不补组权限就打不开设备。

前提：
1. 本机用户已在 `dialout` 组：`sudo usermod -aG dialout $USER`（**重新登录后生效**）。

然后照常：界面里选「串口」→ 下拉框会**自动列出并优先显示**外部 USB 串口（`ttyUSB`/`ttyACM`），
插入/拔出后约 1 秒内自动刷新（也可点 ⟳ 手动刷新）→ 选端口 → 连接。
若极个别发行版设备组/主设备号不同、或仍看不到设备，可临时用 `--privileged` 跑一次排查（日常不建议常开特权模式）。

## 本机原生构建（可选，便于 IDE 调试）

```bash
sudo apt install build-essential cmake qt6-base-dev qt6-serialport-dev qt6-charts-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/bin/foc-tools --simulate
```

## 安装 .deb

```bash
sudo apt install ./dist/foc-tools_*.deb      # 自动解决 Qt 运行时依赖
# 之后可在应用菜单找到 "FOC 电机上位机", 或命令行运行 foc-tools
```

**串口权限**：访问 `/dev/ttyUSB*`、`/dev/ttyACM*` 需要把当前用户加入 `dialout` 组（装包不会擅自改你的用户组）：

```bash
sudo usermod -aG dialout $USER   # 重新登录后生效
```

## 运行方式

```bash
foc-tools                         # GUI, 手动在界面里选串口/TCP 连接
foc-tools --simulate              # GUI + 内置仿真器自动连接 (无需硬件)
foc-tools --sim-server tcp:5555   # 无头: 仿真器 TCP 服务端 (供另一端连接联调)
foc-tools --sim-server serial:/dev/pts/3   # 无头: 仿真器绑定串口
```

无硬件回环测试：一个终端起 `foc-tools --sim-server tcp:5555`，另一个终端 `foc-tools` 后在界面选 TCP 连 `127.0.0.1:5555`。
串口回环见 `scripts/make-virtual-serial.sh`（用 socat 造虚拟串口对）。

## 单片机固件

上位机与固件共用同一份协议编解码 `firmware_reference/foc_link.{h,c}`，两端永不漂移。

- 协议规范：[`docs/protocol.md`](docs/protocol.md)
- ESP32 (Arduino) 示例：`firmware_reference/esp32_arduino_example/`（串口 + WiFi，含内置仿真，裸板即可联调）
- STM32 (HAL) 接入片段：`firmware_reference/stm32_hal_example/`
- 接真实电机：把示例里标 `>>> REAL FOC` 的仿真替换成你的 FOC（如 SimpleFOC）即可

## 工程结构

```
firmware_reference/  两端共用的协议编解码 + ESP32/STM32 参考固件
src/core/            协议封装、类型、阶跃分析
src/transport/       ITransport 抽象 + 串口 + TCP
src/link/            MotorLink (命令/遥测/重连/看门狗)
src/sim/             电机仿真器 + 仿真服务端
src/widgets/         FOC仪表盘 / 仪表 / 曲线 / 控制 / PID / 连接栏 / 控制台
src/app/             主窗口、主题、入口
tests/               协议/链路/阶跃 单元与集成测试
docker/ scripts/     Docker 构建环境与封装脚本
packaging/           .desktop + 图标
```

## 许可

你自己的代码默认 MIT（见 `LICENSE`）。运行时动态链接 Qt6（LGPLv3）。
