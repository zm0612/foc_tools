# FOC 上位机构建/测试/打包环境
# 基于 Ubuntu 24.04 LTS (Qt 6.4)。在此镜像内构建的二进制可在 24.04/26.04 运行。
FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential \
        cmake \
        ninja-build \
        pkg-config \
        qt6-base-dev \
        qt6-serialport-dev \
        qt6-charts-dev \
        libgl1-mesa-dev \
        libxcb-cursor0 \
        libxkbcommon-x11-0 \
        dpkg-dev \
        file \
        lintian \
        xvfb \
        socat \
        ca-certificates \
    && rm -rf /var/lib/apt/lists/*

# 无头渲染默认用 offscreen 平台插件
ENV QT_QPA_PLATFORM=offscreen

# 中文字体 (单独一层: 保持上面的 Qt 大层缓存, 让截图/GUI 正确显示中文)
RUN apt-get update && apt-get install -y --no-install-recommends \
        fonts-noto-cjk \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /work
CMD ["bash"]
