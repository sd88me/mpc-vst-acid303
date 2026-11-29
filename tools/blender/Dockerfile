# Headless Blender (the official 4.2 LTS build: Cycles with OpenImageDenoise) for the skin renders:
#   docker build -t analogspice-blender tools/blender      (or any tag, named in BLENDER_IMAGE)
FROM ubuntu:24.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates curl xz-utils libx11-6 libxi6 libxxf86vm1 libxfixes3 libxrender1 libgl1 \
        libxkbcommon0 libsm6 libice6 libegl1 libglib2.0-0 fonts-dejavu-core && rm -rf /var/lib/apt/lists/*
RUN curl -fsSL https://download.blender.org/release/Blender4.2/blender-4.2.3-linux-x64.tar.xz | tar -xJ -C /opt && ln -s /opt/blender-4.2.3-linux-x64/blender /usr/local/bin/blender
WORKDIR /w
