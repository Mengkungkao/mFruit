# mFruit OS build container: Debian Trixie arm64 with the Debian packaging tools.
# Build and use it through the Makefile at the repository root (make shell,
# make package PKG=<name>). GLib's headers, dbus-daemon, Python's GLib
# bindings and systemd (for busctl) are for tests/test_core.py, which builds
# mfruitos-core and runs it on a private session bus. libgudev's headers and
# umockdev, which makes USB devices up, are for tests/test_hardware.py. GPIO
# Zero, smbus2 and bme280 are for tests/test_gpio_helper.py, on mock pins.
# PySide6 and the QML modules are for tests/test_app_tools.py, which opens the
# window of the template for app authors.
#
# BUILD_UID and BUILD_GID are the user and group that the Makefile runs the
# container as. sbuild and mmdebstrap need that user to have a name and a
# range of subordinate IDs for their user namespaces.
FROM debian:trixie

RUN if [ "$(dpkg --print-architecture)" != arm64 ]; then \
      echo "mFruit OS builds arm64 only: use docker build --platform linux/arm64" >&2; \
      exit 1; \
    fi

RUN apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      build-essential \
      ca-certificates \
      cmake \
      curl \
      dbus-daemon \
      debhelper \
      devscripts \
      fakeroot \
      gir1.2-glib-2.0 \
      gir1.2-umockdev-1.0 \
      git \
      git-buildpackage \
      gnupg \
      iproute2 \
      libarchive-dev \
      libcurl4-openssl-dev \
      libgcrypt20-dev \
      libglib2.0-dev \
      libgudev-1.0-dev \
      libjson-glib-dev \
      liblayershellqtinterface-dev \
      librsvg2-bin \
      lintian \
      mmdebstrap \
      ninja-build \
      pkgconf \
      python3 \
      python3-bme280 \
      python3-gi \
      python3-gpiozero \
      python3-jsonschema \
      python3-pyside6.qtquick \
      python3-pytest \
      python3-smbus2 \
      python3-venv \
      qml6-module-qtquick \
      qml6-module-qtquick-effects \
      qml6-module-qtquick-shapes \
      qml6-module-qtquick-templates \
      qml6-module-qtquick-window \
      qt6-base-dev \
      qt6-declarative-dev \
      qt6-tools-dev \
      qt6-wayland-dev \
      reprepro \
      sbuild \
      shellcheck \
      sqv \
      systemd \
      uidmap \
      umockdev \
      zstd \
 && rm -rf /var/lib/apt/lists/*

ARG BUILD_UID=1000
ARG BUILD_GID=1000
RUN getent group "$BUILD_GID" >/dev/null || groupadd --gid "$BUILD_GID" builder \
 && if ! getent passwd "$BUILD_UID" >/dev/null; then \
      useradd --uid "$BUILD_UID" --gid "$BUILD_GID" --home-dir /tmp --no-create-home builder; \
    fi \
 && name=$(getent passwd "$BUILD_UID" | cut -d: -f1) \
 && echo "$name:100000:65536" >> /etc/subuid \
 && echo "$name:100000:65536" >> /etc/subgid

WORKDIR /src
