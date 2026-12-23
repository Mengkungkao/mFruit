# Installs the mFruit OS desktop session: mfruitos-session, its labwc
# configuration in /etc/xdg/labwc/, its systemd user target and splash and its
# wayland-sessions entry. session/ is a link to desktop/session; build/package.sh
# copies what it points to into the source package.

PREFIX     ?= /usr
SYSCONFDIR ?= /etc
BIN_DIR     = $(DESTDIR)$(PREFIX)/bin
LABWC_DIR   = $(DESTDIR)$(SYSCONFDIR)/xdg/labwc
USER_UNITS  = $(DESTDIR)$(PREFIX)/lib/systemd/user
SESSIONS    = $(DESTDIR)$(PREFIX)/share/wayland-sessions

all:

install:
	install -d $(BIN_DIR) $(LABWC_DIR) $(USER_UNITS) $(SESSIONS)
	install -m 0755 session/mfruitos-session $(BIN_DIR)/
	install -m 0644 session/labwc/rc.xml session/labwc/menu.xml session/labwc/environment $(LABWC_DIR)/
	install -m 0644 session/labwc/autostart session/labwc/shutdown $(LABWC_DIR)/
	install -m 0644 session/systemd/mfruitos-session.target session/systemd/mfruitos-splash.service $(USER_UNITS)/
	install -m 0644 session/mfruitos.desktop $(SESSIONS)/

clean:

.PHONY: all install clean
