# Sky Shriek
#   make          build for the CardputerZero / Raspberry Pi (framebuffer)
#   make sdl      build the desktop preview (needs SDL2)
#   sudo make install   add the game to the CardputerZero launcher's app list
#   sudo make uninstall remove it again
#   make test     run the loudness and flight-rule tests
#   make headless build the scripted screenshot driver

CC      ?= cc
CFLAGS  ?= -O2
CFLAGS  += -std=c11 -Wall -Wextra
CORE    := src/game.c src/mic.c
GAME    := src/main.c src/app.c src/gfx.c $(CORE)
HEADERS := $(wildcard src/*.h)

all: skyshriek

skyshriek: $(GAME) src/plat_fb.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ $(GAME) src/plat_fb.c -lm

sdl: skyshriek-sdl
skyshriek-sdl: $(GAME) src/plat_sdl.c $(HEADERS)
	$(CC) $(CFLAGS) $$(sdl2-config --cflags) -o $@ $(GAME) src/plat_sdl.c \
		$$(sdl2-config --libs) -lm

headless: skyshriek-headless
skyshriek-headless: $(GAME) src/plat_headless.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ $(GAME) src/plat_headless.c -lm

test: test_core
	./test_core
test_core: tests/test_core.c $(CORE) $(HEADERS)
	$(CC) $(CFLAGS) -o $@ tests/test_core.c $(CORE) -lm

# The stock launcher lists every .desktop file in its applications folder and
# gives an app started from there the whole screen.
APPLAUNCH ?= /usr/share/APPLaunch

install: skyshriek
	install -d $(APPLAUNCH)/bin $(APPLAUNCH)/applications $(APPLAUNCH)/share/images
	install -m 644 assets/skyshriek_100.png $(APPLAUNCH)/share/images/skyshriek_100.png
	install -m 755 skyshriek $(APPLAUNCH)/bin/skyshriek
	install -m 644 skyshriek.desktop $(APPLAUNCH)/applications/skyshriek.desktop

uninstall:
	$(RM) $(APPLAUNCH)/bin/skyshriek $(APPLAUNCH)/applications/skyshriek.desktop \
		$(APPLAUNCH)/share/images/skyshriek_100.png

clean:
	$(RM) skyshriek skyshriek-sdl skyshriek-headless test_core

.PHONY: all sdl headless test clean install uninstall
