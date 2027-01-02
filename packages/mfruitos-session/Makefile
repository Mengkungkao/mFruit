# Installs the mFruit OS desktop session: mfruitos-session, its labwc
# configuration in /etc/xdg/labwc/, its systemd user target, the services
# that put the screens back as Settings set them and make the person's
# folders, its wayland-sessions entry, and the service that reads the desktop
# into memory beside the login screen. session/ is a link to desktop/session;
# build/package.sh copies what it points to into the source package.

PREFIX     ?= /usr
SYSCONFDIR ?= /etc
BIN_DIR     = $(DESTDIR)$(PREFIX)/bin
LABWC_DIR   = $(DESTDIR)$(SYSCONFDIR)/xdg/labwc
LIBEXEC_DIR = $(DESTDIR)$(PREFIX)/libexec/mfruitos-session
UNITS       = $(DESTDIR)$(PREFIX)/lib/systemd/system
USER_UNITS  = $(DESTDIR)$(PREFIX)/lib/systemd/user
SESSIONS    = $(DESTDIR)$(PREFIX)/share/wayland-sessions

all:

install:
	install -d $(BIN_DIR) $(LIBEXEC_DIR) $(LABWC_DIR) $(UNITS) $(USER_UNITS) $(SESSIONS)
	install -m 0755 session/mfruitos-session $(BIN_DIR)/
	install -m 0755 session/preload $(LIBEXEC_DIR)/
	install -m 0644 session/labwc/rc.xml session/labwc/menu.xml session/labwc/environment $(LABWC_DIR)/
	install -m 0644 session/labwc/autostart session/labwc/shutdown $(LABWC_DIR)/
	install -m 0644 session/systemd/mfruitos-session.target $(USER_UNITS)/
	install -m 0644 session/systemd/mfruitos-displays.service session/systemd/mfruitos-user-folders.service $(USER_UNITS)/
	install -d $(USER_UNITS)/xdg-desktop-portal-rewrite-launchers.service.d
	install -m 0644 session/systemd/xdg-desktop-portal-rewrite-launchers.service.d/mfruitos.conf $(USER_UNITS)/xdg-desktop-portal-rewrite-launchers.service.d/
	install -m 0644 session/systemd/mfruitos-preload.service $(UNITS)/
	install -m 0644 session/mfruitos.desktop $(SESSIONS)/

clean:

.PHONY: all install clean
