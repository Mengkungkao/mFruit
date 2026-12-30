# Installs the MFruit QML module and the Gallery, and lints them with qmllint.
# MFruit/ and gallery/ are links to desktop/themes/MFruit and desktop/gallery;
# build/package.sh copies what they point to into the source package.

PREFIX      ?= /usr
MULTIARCH   ?= $(shell dpkg-architecture -qDEB_HOST_MULTIARCH)
QML_DIR      = $(DESTDIR)$(PREFIX)/lib/$(MULTIARCH)/qt6/qml/MFruit
GALLERY_DIR  = $(DESTDIR)$(PREFIX)/share/mfruitos-theme/gallery
BIN_DIR      = $(DESTDIR)$(PREFIX)/bin
QMLLINT     ?= /usr/lib/qt6/bin/qmllint

all:

# Any warning fails, including an import qmllint cannot find.
check:
	$(QMLLINT) --max-warnings 0 -I . MFruit/*.qml gallery/*.qml

install:
	install -d $(QML_DIR) $(GALLERY_DIR) $(BIN_DIR)
	install -m 0644 MFruit/qmldir MFruit/*.qml MFruit/*.js $(QML_DIR)/
	install -m 0644 gallery/*.qml gallery/*.js $(GALLERY_DIR)/
	install -m 0755 gallery/mfruit-gallery $(BIN_DIR)/

clean:

.PHONY: all check install clean
