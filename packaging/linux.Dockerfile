# Build environment for the portable Linux package.
# Debian 12 (bookworm) so the result runs on Debian 12+ and current Arch.
FROM debian:bookworm-slim

RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build python3-venv ca-certificates curl file xz-utils patchelf \
    desktop-file-utils fonts-dejavu-core \
    libgl1-mesa-dev libegl1-mesa-dev libxkbcommon-dev libxkbcommon-x11-0 libxcb-cursor0 \
    libxcb-icccm4 libxcb-image0 libxcb-keysyms1 libxcb-render-util0 libxcb-shape0 \
    libxcb-xinerama0 libxcb-xkb1 libdbus-1-3 libfontconfig1 \
    libwayland-client0 libwayland-cursor0 libwayland-egl1 libx11-xcb1 libsm6 \
    libnss3 libssl3 \
    && rm -rf /var/lib/apt/lists/*

# Official Qt 6.8.3 via aqtinstall; the base install already contains
# qtwayland and qtsvg.
RUN python3 -m venv /opt/aqt \
    && /opt/aqt/bin/pip install --no-cache-dir aqtinstall==3.3.0 \
    && /opt/aqt/bin/aqt install-qt linux desktop 6.8.3 linux_gcc_64 -O /opt/Qt

ENV PATH=/opt/Qt/6.8.3/gcc_64/bin:$PATH \
    CMAKE_PREFIX_PATH=/opt/Qt/6.8.3/gcc_64 \
    QMAKE=/opt/Qt/6.8.3/gcc_64/bin/qmake \
    QML_SOURCES_PATHS=/src/src \
    APPIMAGE_EXTRACT_AND_RUN=1

# The repo is mounted at /src (read-only); packages go to /out.
ENTRYPOINT ["bash", "/src/packaging/linux.sh"]
