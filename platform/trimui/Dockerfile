# Cross-compiler for the TrimUI Brick Pro (Allwinner A133P, aarch64 Linux).
# Debian bullseye has glibc 2.31, older than the device's, so the binary runs there.
FROM debian:bullseye
RUN dpkg --add-architecture arm64 && apt-get update && \
    DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      crossbuild-essential-arm64 cmake make pkg-config libsdl2-dev:arm64 && \
    rm -rf /var/lib/apt/lists/*
WORKDIR /src
