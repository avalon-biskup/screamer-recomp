FROM ubuntu:22.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends g++ cmake ninja-build pkg-config \
  libwayland-dev wayland-protocols libxkbcommon-dev libdecor-0-dev libegl-dev libgl-dev libgles-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev \
  libxfixes-dev libxi-dev libxss-dev libpipewire-0.3-dev libpulse-dev libasound2-dev libudev-dev libdbus-1-dev && rm -rf /var/lib/apt/lists/*
