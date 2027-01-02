# Helpers for the mFruit OS build container. Needs Docker. Builds arm64 only:
# on an x86 machine Docker runs the container through QEMU, which works but is
# 5-10 times slower.
#
#   make image                 build the container image
#   make shell                 open a shell in the container
#   make package PKG=<name>    build packages/<name> with sbuild into build/out/<name>/
#   make packages              build every package under packages/; with
#                              PART=2/5 only the second part of five
#                              (build/packages-part.py), as CI does
#   make lint                  shellcheck and the hardware guard
#   make test                  the Python tests
#   make pkgtest               install the built packages with dpkg, as root
#                              in a throwaway container (after make packages);
#                              screenshots of the boot splash and the Gallery
#                              go to build/out/pkgtest/. Then the QML tests of
#                              test_theme.py, with the Qt that apt installed.
#                              Needs the network for apt.
#   make catalogue             fetch and check the apps in catalogue/, and make the
#                              catalogue in build/out/catalogue/
#   make check                 lint, test, packages and pkgtest, as CI runs them
#   make archive ARGS=...      run build/archive/publish.sh, as CI does
#   make os-image              build the mFruit OS SD card image with pi-gen
#                              (build/image.sh) into build/out/image/ and check
#                              it. Needs privileged Docker and sudo.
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

# Shell scripts that shellcheck checks: *.sh, *.bash, and package scripts and
# programs that have no extension.
SCRIPTS = "*.sh" "packages/*/debian/*.preinst" "packages/*/debian/*.postinst" \
	"packages/*/debian/*.prerm" "packages/*/debian/*.postrm" \
	"packages/*/update-motd.d/*" \
	"packages/mfruitos-venv/mfruit-venv" "packages/*/*.bash" \
	"packages/mfruitos-firstboot/firstboot" "packages/mfruitos-firstboot/power-check" \
	"packages/mfruitos-firstboot/cloud-init-done" \
	"packages/mfruitos-update/update-check" "desktop/gallery/mfruit-gallery" \
	"desktop/greeter/mfruitos-greeter" "desktop/greeter/greeter-session" \
	"desktop/greeter/boot-to-desktop" "desktop/greeter/plymouth-quit" \
	"desktop/session/mfruitos-session" \
	"desktop/shell/mfruit-shell"

.PHONY: image shell package pkg-given packages lint test pkgtest check catalogue archive os-image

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
	@set -e; names=$$(build/packages-part.py $(PART)); for pkg in $$names; do \
		echo "== $$pkg"; \
		$(SBUILD) $(IMAGE) build/package.sh "$$pkg"; \
	done

lint: image
	$(RUN) $(IMAGE) sh -c 'git ls-files -z $(SCRIPTS) | xargs -0 -r shellcheck -x'
	$(RUN) $(IMAGE) sh tests/hardware-guard.sh

test: image
	$(RUN) $(IMAGE) python3 -m pytest -q -rs -p no:cacheprovider tests

# Runs as root, so the source is mounted read-only; only build/out/pkgtest/ is
# writable, and its files are handed back to the calling user.
PKGTESTS = tests/test_boot_config_dpkg.py tests/test_plymouth_theme_dpkg.py \
	tests/test_firstboot_dpkg.py tests/test_theme_dpkg.py tests/test_theme.py

pkgtest: image
	mkdir -p build/out/pkgtest
	$(DOCKER) run --rm --platform $(PLATFORM) -e PYTHONDONTWRITEBYTECODE=1 \
		-e MFRUITOS_DPKG_TEST=1 -e MFRUITOS_TEST_OUT=/out \
		-v "$(CURDIR)":/src:ro -v "$(CURDIR)/build/out/pkgtest":/out -w /src $(IMAGE) \
		sh -c 'status=0; python3 -m pytest -q -rs -p no:cacheprovider $(PKGTESTS) || status=$$?; \
			chown -R $(UID):$(GID) /out; exit $$status'

check: lint test packages pkgtest

catalogue: image
	$(RUN) $(IMAGE) build/catalogue/make.sh

archive: image
	$(RUN) -e MFRUITOS_ARCHIVE_SIGNING_KEY -e GITHUB_TOKEN -e ARCHIVE_TRUST_COMMIT $(IMAGE) build/archive/publish.sh $(ARGS)

os-image:
	git submodule update --init build/pi-gen
	build/image.sh
	tests/image/check-image.sh build/out/image
