# Cross-compiler for the TrimUI Brick Pro (Allwinner A133P, aarch64 Linux).
# Ubuntu 20.04 has glibc 2.31, old enough for the binary to run on the device, and its
# package servers still carry matching amd64 + arm64 updates (needed to install arm64 SDL2).
FROM ubuntu:20.04
ENV DEBIAN_FRONTEND=noninteractive
RUN sed -i 's/^deb /deb [arch=amd64] /' /etc/apt/sources.list && \
    echo "deb [arch=arm64] http://ports.ubuntu.com/ubuntu-ports focal main universe" > /etc/apt/sources.list.d/arm64.list && \
    echo "deb [arch=arm64] http://ports.ubuntu.com/ubuntu-ports focal-updates main universe" >> /etc/apt/sources.list.d/arm64.list && \
    echo "deb [arch=arm64] http://ports.ubuntu.com/ubuntu-ports focal-security main universe" >> /etc/apt/sources.list.d/arm64.list && \
    dpkg --add-architecture arm64 && \
    apt-get update && \
    apt-get install -y --no-install-recommends \
      crossbuild-essential-arm64 cmake make pkg-config libsdl2-dev:arm64 && \
    rm -rf /var/lib/apt/lists/*
WORKDIR /src
