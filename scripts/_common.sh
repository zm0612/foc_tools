#!/usr/bin/env bash
# scripts/_common.sh -- 各脚本共用的 Docker 辅助函数
set -euo pipefail

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
IMAGE="${FOC_TOOLS_IMAGE:-foc-tools-build}"

# 确保构建镜像存在 (不存在则构建)
ensure_image() {
    if ! docker image inspect "$IMAGE" >/dev/null 2>&1; then
        echo ">> 构建 Docker 镜像 $IMAGE ..."
        docker build -t "$IMAGE" -f "$PROJECT_ROOT/docker/Dockerfile" "$PROJECT_ROOT/docker"
    fi
}

# 在容器内以当前用户身份执行一条命令, 仓库挂到 /work
# 用 --user 避免在宿主机生成 root 所有的构建产物
dkr() {
    docker run --rm \
        -v "$PROJECT_ROOT":/work -w /work \
        --user "$(id -u):$(id -g)" \
        -e HOME=/tmp \
        "$IMAGE" bash -lc "$1"
}
