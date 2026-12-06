# Cross-compiler for the TrimUI Brick Pro (Allwinner A133P, aarch64 Linux).
# Debian bullseye has glibc 2.31, older than the device's, so the binary runs there.
# Bullseye is past end of life: its security-update files have been removed from the normal
# mirrors, so only the main release is used. If that disappears too, use archive.debian.org.
FROM debian:bullseye
RUN dpkg --add-architecture arm64 && rm -f /etc/apt/sources.list.d/* && \
    PKGS="crossbuild-essential-arm64 cmake make pkg-config libsdl2-dev:arm64" && \
    ( ( echo "deb http://deb.debian.org/debian bullseye main" > /etc/apt/sources.list && \
        apt-get update && \
        DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends $PKGS ) || \
      ( echo "deb http://archive.debian.org/debian bullseye main" > /etc/apt/sources.list && \
        apt-get -o Acquire::Check-Valid-Until=false update && \
        DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends $PKGS ) ) && \
    rm -rf /var/lib/apt/lists/*
WORKDIR /src
