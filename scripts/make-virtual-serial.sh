#!/usr/bin/env bash
# 用 socat 创建一对虚拟串口, 用于无硬件联调 SerialTransport。
# 一端接仿真器, 另一端接上位机 GUI, 均选 "串口" 传输。
#
# 提示: 若只想做无硬件回环测试, 用 TCP 更简单, 无需 socat:
#     终端1: build/bin/foc-tools --simulate --tcp 5555
#     终端2: build/bin/foc-tools              (GUI 里选 TCP, 连 127.0.0.1:5555)
set -euo pipefail

A=/tmp/foc_tty_a
B=/tmp/foc_tty_b

if ! command -v socat >/dev/null 2>&1; then
    echo "!! 本机未安装 socat。两种方式二选一:"
    echo "   1) sudo apt install socat   然后重跑本脚本"
    echo "   2) 直接用 TCP 回环 (见本脚本顶部注释), 无需 socat"
    exit 1
fi

echo ">> 创建虚拟串口对: $A <-> $B"
echo "   仿真器侧:  build/bin/foc-tools --simulate --serial $A"
echo "   上位机侧:  build/bin/foc-tools   (选串口, 打开 $B, 波特率随意)"
echo "   Ctrl-C 结束。"
exec socat -d -d \
    pty,raw,echo=0,link="$A" \
    pty,raw,echo=0,link="$B"
