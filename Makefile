CROSS_COMPILE ?=
CC            := $(CROSS_COMPILE)gcc
PREFIX        ?= /usr/local
SYSCONFDIR    ?= /etc/lanix-shell

CFLAGS  ?= -std=c99 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -Wall -Wextra -O2 -pipe
LDFLAGS ?=
LDLIBS  := -lX11 -lXtst

CORE_SRCS := src/util.c src/config.c src/sysinfo.c src/modes.c
GUI_SRCS  := src/wm.c src/osk.c src/ui.c src/main.c
ALL_SRCS  := $(CORE_SRCS) $(GUI_SRCS)

TARGET    := lanix-shell
TEST_BIN  := test_core

.PHONY: all test install clean

all: $(TARGET)

$(TARGET): $(ALL_SRCS)
	$(CC) $(CFLAGS) -o $@ $(ALL_SRCS) $(LDFLAGS) $(LDLIBS)

$(TEST_BIN): $(CORE_SRCS) tests/test_core.c
	$(CC) $(CFLAGS) -Isrc -o $@ $(CORE_SRCS) src/osk.c tests/test_core.c -lX11 -lXtst

test: $(TEST_BIN)
	./$(TEST_BIN)

install: $(TARGET)
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 0755 $(TARGET) $(DESTDIR)$(PREFIX)/bin/$(TARGET)
	install -d $(DESTDIR)$(SYSCONFDIR)
	install -m 0644 config/config.conf $(DESTDIR)$(SYSCONFDIR)/config.conf
	install -m 0644 config/apps.conf   $(DESTDIR)$(SYSCONFDIR)/apps.conf
	install -m 0644 config/modes.conf  $(DESTDIR)$(SYSCONFDIR)/modes.conf

clean:
	rm -f $(TARGET) $(TARGET)-armhf $(TEST_BIN)
