PREFIX ?= /usr

all:

install:
	install -D -m 0755 boot-config.sh \
		$(DESTDIR)$(PREFIX)/lib/mfruitos-boot-config/boot-config
	install -D -m 0644 mfruitos-config.txt \
		$(DESTDIR)$(PREFIX)/share/mfruitos-boot-config/mfruitos-config.txt

.PHONY: all install
