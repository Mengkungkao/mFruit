PREFIX ?= /usr
CFLAGS ?= -O2
CFLAGS += -Wall -Wextra

all: mfruitos-hello

mfruitos-hello: hello.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ hello.c

install: mfruitos-hello
	install -D -m 0755 mfruitos-hello $(DESTDIR)$(PREFIX)/bin/mfruitos-hello
	install -D -m 0644 mfruitos-hello.1 $(DESTDIR)$(PREFIX)/share/man/man1/mfruitos-hello.1

clean:
	rm -f mfruitos-hello

.PHONY: all install clean
