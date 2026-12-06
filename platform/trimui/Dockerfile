# Cross-compiler for the TrimUI Brick Pro (Allwinner A133P, aarch64 Linux).
# Debian bullseye has glibc 2.31, older than the device's, so the binary runs there.
# Bullseye is past end of life, so if the normal mirrors no longer carry it, use the archive.
FROM debian:bullseye
RUN dpkg --add-architecture arm64 && \
    (apt-get update || ( \
      echo "deb http://archive.debian.org/debian bullseye main" > /etc/apt/sources.list && \
      echo "deb http://archive.debian.org/debian-security bullseye-security main" >> /etc/apt/sources.list && \
      rm -f /etc/apt/sources.list.d/* && \
      apt-get -o Acquire::Check-Valid-Until=false update )) && \
    DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      crossbuild-essential-arm64 cmake make pkg-config libsdl2-dev:arm64 && \
    rm -rf /var/lib/apt/lists/*
WORKDIR /src
