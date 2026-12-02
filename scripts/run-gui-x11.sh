#!/usr/bin/env bash
# 通过 X11/XWayland 转发在容器内运行 GUI, 在本机桌面显示。
# 默认直接打开 GUI (未连接, 可在界面里选串口/TCP)。用法:
#   scripts/run-gui-x11.sh                 # 打开 GUI, 手动选串口/TCP 连接
#   scripts/run-gui-x11.sh --simulate      # 自动连接内置仿真器 (无需硬件)
#   scripts/run-gui-x11.sh --tcp 127.0.0.1:5555
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/_common.sh"

ensure_image

if [ ! -x "$PROJECT_ROOT/build/bin/foc-tools" ]; then
    echo ">> 未发现已构建二进制, 先执行构建 ..."
    "$PROJECT_ROOT/scripts/docker-build.sh"
fi

if [ -z "${DISPLAY:-}" ]; then
    echo "!! 环境变量 DISPLAY 未设置。"
    echo "   若在纯 Wayland 会话且无 XWayland, 建议改用本机原生构建运行 GUI,"
    echo "   或 \`sudo apt install qt6-base-dev qt6-serialport-dev qt6-charts-dev\` 后本机构建。"
    exit 1
fi

# 允许本机容器访问 X 服务器 (结束后可 xhost -local:root 收回)
xhost +local:root >/dev/null 2>&1 || true

# ---- 串口透传: 让容器内能看到并读写宿主机的串口 (含运行中热插拔) ----------
# 挂载整个 /dev 让新插入的设备也能实时出现在容器里; 再用 cgroup 规则放开
# 常见串口主设备号 (否则 Docker 默认 device cgroup 会拒绝读写这些字符设备)。
# 容器以 --user 运行只带主 GID, 还需 --group-add 把 dialout/tty/uucp 组的 GID
# 增补进去, 否则没有打开设备节点所属组的权限。
DEV_ARGS=(-v /dev:/dev)
CGROUP_ARGS=(
    --device-cgroup-rule='c 188:* rmw'   # ttyUSB*  (USB-UART)
    --device-cgroup-rule='c 166:* rmw'   # ttyACM*  (USB CDC-ACM)
    --device-cgroup-rule='c 4:* rmw'     # ttyS*    (主板内置串口)
    --device-cgroup-rule='c 204:* rmw'   # ttyTHS*  (部分 ARM 板串口)
)

GROUP_ARGS=()
for grp in dialout tty uucp; do
    gid="$(getent group "$grp" 2>/dev/null | cut -d: -f3 || true)"
    [ -n "$gid" ] && GROUP_ARGS+=("--group-add" "$gid")
done
# ----------------------------------------------------------------------

ARGS=("$@")
if [ ${#ARGS[@]} -eq 0 ]; then ARGS=(); fi

echo ">> 在容器内启动 GUI (DISPLAY=$DISPLAY), 参数: ${ARGS[*]}"
echo ">> 已透传串口 (挂载 /dev + 串口 cgroup 规则, 支持运行中热插拔; 需要时界面里自动/手动刷新)"

docker run --rm -it \
    -v "$PROJECT_ROOT":/work -w /work \
    "${DEV_ARGS[@]}" \
    "${CGROUP_ARGS[@]}" \
    -e DISPLAY="$DISPLAY" \
    -e QT_QPA_PLATFORM=xcb \
    -e HOME=/tmp \
    -v /tmp/.X11-unix:/tmp/.X11-unix:rw \
    --user "$(id -u):$(id -g)" \
    "${GROUP_ARGS[@]}" \
    "$IMAGE" bash -c \
        'd="/tmp/runtime-$UID"; mkdir -p -m 700 "$d"; export XDG_RUNTIME_DIR="$d"; exec build/bin/foc-tools "$@"' \
        _ "${ARGS[@]}"