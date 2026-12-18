# Draws the theme's PNG images from the SVG sources with rsvg-convert, into
# png/, and installs them with the theme file.

PREFIX    ?= /usr
THEME_DIR  = $(DESTDIR)$(PREFIX)/share/plymouth/themes/mfruitos
LOGO_SIZE  = 160
FRAMES     = 36

all: png/stamp

png/stamp: logo/mfruitos-logo.svg images/lock.svg images/entry.svg \
		images/bullet.svg images/throbber.svg.in
	mkdir -p png
	rsvg-convert -w $(LOGO_SIZE) -h $(LOGO_SIZE) -o png/watermark.png logo/mfruitos-logo.svg
	for name in lock entry bullet; do \
		rsvg-convert -o png/$$name.png images/$$name.svg || exit 1; \
	done
	i=0; while [ $$i -lt $(FRAMES) ]; do \
		sed "s/@ANGLE@/$$((i * 360 / $(FRAMES)))/" images/throbber.svg.in | \
			rsvg-convert -o "png/throbber-$$(printf %04d $$((i + 1))).png" || exit 1; \
		i=$$((i + 1)); \
	done
	touch $@

install: png/stamp
	install -d $(THEME_DIR)
	install -m 0644 mfruitos.plymouth png/*.png $(THEME_DIR)/

clean:
	rm -f png/*.png png/stamp
	if [ -d png ]; then rmdir png; fi

.PHONY: all install clean
