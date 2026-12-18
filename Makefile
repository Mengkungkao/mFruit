# Helpers for the mFruit OS build container. Needs Docker. Builds arm64 only:
# on an x86 machine Docker runs the container through QEMU, which works but is
# 5-10 times slower.
#
#   make image                 build the container image
#   make shell                 open a shell in the container
#   make package PKG=<name>    build packages/<name> with sbuild into build/out/<name>/
#   make packages              build every package under packages/
#   make lint                  shellcheck and the hardware guard
#   make test                  the Python tests
#   make check                 lint, test and packages, as CI runs them
#   make archive ARGS=...      run build/archive/publish.sh, as CI does
#
# sbuild builds in a user namespace, which Docker allows only in a privileged
# container, so package builds run with --privileged.

IMAGE    ?= mfruitos-build
DOCKER   ?= docker
PLATFORM := linux/arm64
UID      := $(shell id -u)
GID      := $(shell id -g)

RUN = $(DOCKER) run --rm --platform $(PLATFORM) \
	--user $(UID):$(GID) -e HOME=/tmp \
	-e PYTHONDONTWRITEBYTECODE=1 \
	-v "$(CURDIR)":/src -w /src
SBUILD = $(RUN) --privileged

# Shell scripts that shellcheck checks: *.sh, and package scripts that have no
# extension.
SCRIPTS = "*.sh" "packages/*/debian/*.preinst" "packages/*/debian/*.postinst" \
	"packages/*/debian/*.prerm" "packages/*/debian/*.postrm" \
	"packages/mfruitos-branding/update-motd.d/*"

.PHONY: image shell package pkg-given packages lint test check archive

image:
	$(DOCKER) build --platform $(PLATFORM) \
		--build-arg BUILD_UID=$(UID) --build-arg BUILD_GID=$(GID) \
		-t $(IMAGE) - < build/Dockerfile

shell: image
	$(SBUILD) -it $(IMAGE) bash

package: pkg-given image
	$(SBUILD) $(IMAGE) build/package.sh "$(PKG)"

pkg-given:
	@test -n "$(PKG)" || { echo "usage: make package PKG=<name>" >&2; exit 2; }

packages: image
	@set -e; for control in packages/*/debian/control; do \
		pkg=$${control#packages/}; pkg=$${pkg%%/*}; \
		echo "== $$pkg"; \
		$(SBUILD) $(IMAGE) build/package.sh "$$pkg"; \
	done

lint: image
	$(RUN) $(IMAGE) sh -c 'git ls-files -z $(SCRIPTS) | xargs -0 -r shellcheck -x'
	$(RUN) $(IMAGE) sh tests/hardware-guard.sh

test: image
	$(RUN) $(IMAGE) python3 -m pytest -q -rs -p no:cacheprovider tests

check: lint test packages

archive: image
	$(RUN) -e MFRUITOS_ARCHIVE_SIGNING_KEY -e GITHUB_TOKEN $(IMAGE) build/archive/publish.sh $(ARGS)
