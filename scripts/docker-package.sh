#!/usr/bin/env bash
# 在 Docker 内构建并打包 .deb, 产物复制到 dist/
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/_common.sh"

ensure_image
echo ">> 构建 + 打包 deb ..."
dkr 'cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
     && cmake --build build -j"$(nproc)" \
     && cd build && cpack -G DEB'

mkdir -p "$PROJECT_ROOT/dist"
cp -v "$PROJECT_ROOT"/build/*.deb "$PROJECT_ROOT/dist/" 2>/dev/null || {
    echo "!! 未找到 .deb 产物"; exit 1; }

echo ">> deb 内容:"
dkr 'for f in dist/*.deb; do echo "== $f =="; dpkg-deb -I "$f"; echo "---- 文件清单 ----"; dpkg-deb -c "$f"; done'
echo ">> 完成。安装包在 dist/"
