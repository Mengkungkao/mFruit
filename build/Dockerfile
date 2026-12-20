# mFruit OS build container: Debian Trixie arm64 with the Debian packaging tools.
# Build and use it through the Makefile at the repository root (make shell,
# make package PKG=<name>).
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
      debhelper \
      devscripts \
      fakeroot \
      git \
      git-buildpackage \
      gnupg \
      iproute2 \
      liblayershellqtinterface-dev \
      librsvg2-bin \
      lintian \
      mmdebstrap \
      ninja-build \
      pkgconf \
      python3 \
      python3-pytest \
      python3-venv \
      qt6-base-dev \
      qt6-declarative-dev \
      qt6-tools-dev \
      qt6-wayland-dev \
      reprepro \
      sbuild \
      shellcheck \
      sqv \
      uidmap \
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
