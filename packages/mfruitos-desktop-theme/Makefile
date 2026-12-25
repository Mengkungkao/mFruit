# Makes the mFruit labwc, GTK 3 and icon themes from the MFruit design tokens
# (system/generate.py reads MFruit/Theme.qml) and installs them with the
# wallpapers, the GSettings defaults and the fontconfig preference. system/ and MFruit/ are
# links to desktop/themes/system and desktop/themes/MFruit; build/package.sh
# copies what they point to into the source package.

PREFIX    ?= /usr
SHARE      = $(DESTDIR)$(PREFIX)/share
SCHEMAS    = $(SHARE)/glib-2.0/schemas
WALLPAPERS = $(SHARE)/backgrounds/mfruitos
FONTCONFIG = $(SHARE)/fontconfig/conf.avail
PYTHON    ?= python3

all: build/share

build/share: system/generate.py system/gtk-3.0/mfruit.css system/gtk-3.0/pcmanfm.css MFruit/Theme.qml
	rm -rf build
	$(PYTHON) system/generate.py build --tokens MFruit/Theme.qml

install: build/share
	install -d $(SHARE)/themes $(SHARE)/icons $(SCHEMAS) $(FONTCONFIG) $(WALLPAPERS)
	cp -R --no-preserve=ownership build/share/themes/. $(SHARE)/themes/
	cp -R --no-preserve=ownership build/share/icons/. $(SHARE)/icons/
	install -m 0644 system/backgrounds/*.svg $(WALLPAPERS)/
	install -m 0644 system/mfruitos.gschema.override $(SCHEMAS)/10_mfruitos-desktop-theme.gschema.override
	install -m 0644 system/fontconfig/56-mfruitos-inter.conf $(FONTCONFIG)/

clean:
	rm -rf build

.PHONY: all install clean
