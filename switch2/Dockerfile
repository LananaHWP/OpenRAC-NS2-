# The builder for OpenRAC on the Nintendo Switch 2: devkitPro's public devkitA64 image, OunceDevKit (libounce, a libnx-compatible library, and
# OunceVK: Vulkan, EGL and OpenGL) installed from source, Clang (hostgen reads the decompilation with it) and Python 3.12 (OpenRAC's tools
# use 3.12's f-strings; the image's Debian 12 has 3.11). The interpreter is Docker's official python:3.12 image for the same Debian release,
# copied into /usr/local, which comes before /usr/bin on the path.
FROM docker.io/library/python:3.12-slim-bookworm AS python

FROM docker.io/devkitpro/devkita64:latest

RUN apt-get update \
    && apt-get install -y --no-install-recommends git curl xz-utils ca-certificates clang llvm lld ccache python3 \
    && rm -rf /var/lib/apt/lists/* \
    && dkp-pacman -Syu --noconfirm switch-dev switch-tools libnx \
    && dkp-pacman -Scc --noconfirm

# libounce / OunceVK / libkaihen over devkitPro.
RUN git clone --depth=1 https://github.com/ouncebrew/ounce-devkit /opt/ounce-devkit \
    && cd /opt/ounce-devkit \
    && sh install.sh

COPY --from=python /usr/local/bin/ /usr/local/bin/
COPY --from=python /usr/local/lib/ /usr/local/lib/
COPY --from=python /usr/local/include/ /usr/local/include/
RUN ldconfig && python3 --version

ENV DEVKITPRO=/opt/devkitpro
ENV DEVKITA64=/opt/devkitpro/devkitA64
ENV PATH="${DEVKITA64}/bin:${DEVKITPRO}/tools/bin:${PATH}"

WORKDIR /build
