# mFruit OS build container: Debian Trixie arm64 with the Debian packaging tools.
# Build and use it through the Makefile at the repository root (make shell,
# make package PKG=<name>).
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
      debhelper \
      devscripts \
      fakeroot \
      git \
      git-buildpackage \
      gnupg \
      liblayershellqtinterface-dev \
      lintian \
      ninja-build \
      pkgconf \
      python3 \
      python3-pytest \
      qt6-base-dev \
      qt6-declarative-dev \
      qt6-tools-dev \
      qt6-wayland-dev \
      reprepro \
      sbuild \
      shellcheck \
      sqv \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /src
