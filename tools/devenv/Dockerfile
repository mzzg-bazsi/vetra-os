# Build/test environment matching the image (Debian Trixie, arm64). Used by CI and for local checks:
#   docker build -t vetra-dev tools/devenv && docker run --rm -v "$PWD:/src" vetra-dev tools/build-shell.sh
FROM debian:trixie
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
      build-essential cmake ninja-build pkg-config git ca-certificates \
      qt6-base-dev qt6-base-private-dev qt6-declarative-dev qt6-declarative-private-dev \
      qt6-shadertools-dev qt6-svg-dev qt6-svg-plugins qt6-virtualkeyboard-dev qt6-virtualkeyboard-plugin \
      qml6-module-qtquick qml6-module-qtquick-window qml6-module-qtquick-virtualkeyboard \
      qml6-module-qtqml-workerscript qml6-module-qtquick-layouts \
      libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev gstreamer1.0-qt6 \
      gstreamer1.0-plugins-good gstreamer1.0-plugins-bad gstreamer1.0-libav gstreamer1.0-gl gstreamer1.0-pipewire \
      fonts-inter libgl1-mesa-dri libegl-mesa0 xvfb xauth qt6-qpa-plugins \
      libboost-all-dev libusb-1.0-0-dev libssl-dev libprotobuf-dev protobuf-compiler \
      libbluetooth-dev libdbus-1-dev libsystemd-dev \
      openjdk-21-jdk-headless librsvg2-bin imagemagick file \
    && rm -rf /var/lib/apt/lists/*
