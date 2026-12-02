#!/usr/bin/env bash
# 在 Docker 内运行单元测试 (无头 offscreen)
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/_common.sh"

ensure_image
echo ">> 构建 + 运行测试 ..."
dkr 'cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
     && cmake --build build -j"$(nproc)" \
     && ctest --test-dir build --output-on-failure'
echo ">> 测试通过。"
