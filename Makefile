# Helpers for the mFruit OS build container. Needs Docker. Builds arm64 only:
# on an x86 machine Docker runs the container through QEMU, which works but is
# 5-10 times slower.
#
#   make image                 build the container image
#   make shell                 open a shell in the container
#   make package PKG=<name>    build packages/<name> into build/out/<name>/
#   make packages              build every package under packages/
#   make lint                  shellcheck and the hardware guard
#   make test                  the Python tests
#   make pkgtest               install the built packages with dpkg, as root
#                              in a throwaway container (after make packages)
#   make check                 lint, test, packages and pkgtest, as CI runs them

IMAGE    ?= mfruitos-build
DOCKER   ?= docker
PLATFORM := linux/arm64

RUN = $(DOCKER) run --rm --platform $(PLATFORM) \
	--user $(shell id -u):$(shell id -g) -e HOME=/tmp \
	-e PYTHONDONTWRITEBYTECODE=1 \
	-v "$(CURDIR)":/src -w /src

.PHONY: image shell package pkg-given packages lint test pkgtest check

image:
	$(DOCKER) build --platform $(PLATFORM) -t $(IMAGE) - < build/Dockerfile

shell: image
	$(RUN) -it $(IMAGE) bash

package: pkg-given image
	$(RUN) $(IMAGE) build/package.sh "$(PKG)"

pkg-given:
	@test -n "$(PKG)" || { echo "usage: make package PKG=<name>" >&2; exit 2; }

packages: image
	@set -e; for control in packages/*/debian/control; do \
		pkg=$${control#packages/}; pkg=$${pkg%%/*}; \
		echo "== $$pkg"; \
		$(RUN) $(IMAGE) build/package.sh "$$pkg"; \
	done

lint: image
	$(RUN) $(IMAGE) sh -c 'git ls-files -z "*.sh" | xargs -0 -r shellcheck'
	$(RUN) $(IMAGE) sh -c 'git ls-files -z "packages/*/debian/preinst" \
		"packages/*/debian/postinst" "packages/*/debian/prerm" \
		"packages/*/debian/postrm" | xargs -0 -r shellcheck -s sh'
	$(RUN) $(IMAGE) sh tests/hardware-guard.sh

test: image
	$(RUN) $(IMAGE) python3 -m pytest -q -rs -p no:cacheprovider tests

# Runs as root, so the source is mounted read-only.
pkgtest: image
	$(DOCKER) run --rm --platform $(PLATFORM) -e PYTHONDONTWRITEBYTECODE=1 \
		-e MFRUITOS_DPKG_TEST=1 -v "$(CURDIR)":/src:ro -w /src $(IMAGE) \
		python3 -m pytest -q -rs -p no:cacheprovider tests/test_boot_config_dpkg.py

check: lint test packages pkgtest
