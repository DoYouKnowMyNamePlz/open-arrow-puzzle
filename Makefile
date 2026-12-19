CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -std=c11
SDL_CFLAGS := $(shell pkg-config --cflags sdl2)
SDL_LIBS := $(shell pkg-config --libs sdl2)

APP_ID = io.github.DoYouKnowMyNamePlz.OpenArrowPuzzle

.PHONY: all clean install

all: open-arrow-puzzle

SOURCES = src/main.c src/audio.c

open-arrow-puzzle: $(SOURCES) src/audio.h
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -o $@ $(SOURCES) $(SDL_LIBS) -lm

clean:
	rm -f open-arrow-puzzle

install: open-arrow-puzzle
	install -Dm755 open-arrow-puzzle $(DESTDIR)/app/bin/open-arrow-puzzle
	install -Dm644 $(APP_ID).desktop $(DESTDIR)/app/share/applications/$(APP_ID).desktop
	install -Dm644 icon.png $(DESTDIR)/app/share/icons/hicolor/512x512/apps/$(APP_ID).png
	install -Dm644 metainfo.xml $(DESTDIR)/app/share/metainfo/$(APP_ID).metainfo.xml
	install -Dm644 "Game Music.mp3" $(DESTDIR)/app/share/open-arrow-puzzle/"Game Music.mp3"
	install -Dm644 dbsound-short-simple-whoosh-609448.mp3 $(DESTDIR)/app/share/open-arrow-puzzle/dbsound-short-simple-whoosh-609448.mp3
	install -Dm644 Fail.mp3 $(DESTDIR)/app/share/open-arrow-puzzle/Fail.mp3
