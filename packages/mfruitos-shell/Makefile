# Installs the mFruit OS shell (QML, run by Qt's qml tool), its launcher and
# its systemd user service, and lints the QML with qmllint. shell/ is a link
# to desktop/shell, and MFruit/ to desktop/themes/MFruit, which the shell
# imports; build/package.sh copies what they point to into the source
# package. Only the shell is installed: mfruitos-theme has MFruit.

PREFIX    ?= /usr
SHELL_DIR  = $(DESTDIR)$(PREFIX)/share/mfruitos-shell
BIN_DIR    = $(DESTDIR)$(PREFIX)/bin
USER_UNITS = $(DESTDIR)$(PREFIX)/lib/systemd/user
QMLLINT   ?= /usr/lib/qt6/bin/qmllint

all:

# Any warning fails. The layer-shell module ships no type information, so
# ShellWindow.qml, which alone uses it, is linted without the checks that
# need it.
check:
	$(QMLLINT) --max-warnings 0 -I . shell/Main.qml
	$(QMLLINT) --max-warnings 0 --unresolved-type disable --missing-property disable \
		--unqualified disable -I . shell/ShellWindow.qml

install:
	install -d $(SHELL_DIR) $(BIN_DIR) $(USER_UNITS)
	install -m 0644 shell/*.qml $(SHELL_DIR)/
	install -m 0755 shell/mfruit-shell $(BIN_DIR)/
	install -m 0644 shell/systemd/mfruit-shell.service $(USER_UNITS)/

clean:

.PHONY: all check install clean
