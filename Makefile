CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -std=c11
SDL_CFLAGS := $(shell pkg-config --cflags sdl2)
SDL_LIBS := $(shell pkg-config --libs sdl2)

APP_ID = io.github.DoYouKnowMyNamePlz.OpenArrowPuzzle

.PHONY: all clean install

all: open-arrow-puzzle

open-arrow-puzzle: src/main.c
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -o $@ $< $(SDL_LIBS) -lm

clean:
	rm -f open-arrow-puzzle

install: open-arrow-puzzle
	install -Dm755 open-arrow-puzzle $(DESTDIR)/app/bin/open-arrow-puzzle
	install -Dm644 $(APP_ID).desktop $(DESTDIR)/app/share/applications/$(APP_ID).desktop
	install -Dm644 icon.png $(DESTDIR)/app/share/icons/hicolor/512x512/apps/$(APP_ID).png
	install -Dm644 metainfo.xml $(DESTDIR)/app/share/metainfo/$(APP_ID).metainfo.xml
