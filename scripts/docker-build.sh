#!/usr/bin/env bash
# 在 Docker 内配置并构建项目
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/_common.sh"

ensure_image
echo ">> 配置 + 构建 (Release) ..."
dkr 'cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build -j"$(nproc)"'
echo ">> 完成。产物在 build/bin/"
