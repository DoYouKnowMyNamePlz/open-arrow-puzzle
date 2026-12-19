# Open Arrow Puzzle

A small arrow-escape puzzle game for Linux. Tap an arrow to pull its line out
of the board, following every bend. A line can only escape when its path is
clear, so the order of taps matters. Clear all lines to finish the level.

<img width="360" height="360" alt="OIG3 o6" src="https://github.com/user-attachments/assets/0edbba9a-719e-4eaa-9b4d-f6f7f4693118" />


## Install

### Flatpak

```bash
flatpak install --user ./io.github.DoYouKnowMyNamePlz.OpenArrowPuzzle.flatpak
flatpak run io.github.DoYouKnowMyNamePlz.OpenArrowPuzzle
```

### AppImage

```bash
chmod +x Open-Arrow-Puzzle-x86_64.AppImage
./Open-Arrow-Puzzle-x86_64.AppImage
```

### From source

Needs a C compiler and SDL2 development files.

```bash
make
./open-arrow-puzzle
```

## Controls

| Action | Input |
|---|---|
| Pull an arrow | Left-click on its line |
| Pan the board | Left-click and drag |
| Toggle grid lines | Small `#` box at top-right, `G`, or pause menu |
| Zoom | Mouse wheel, `+` / `-` |
| Pause menu | `Esc`, `P`, or the pause button |
| Restart level | `R` |
| Previous / next level | `<` / `>` or arrow keys |
| Quit | `Q` |

The pause menu has Resume, Restart, Previous, Next and Level Select, plus
MUSIC and SOUND sliders — open it with `Esc` or `P`. Levels unlock in order:
each level becomes available after the previous one is cleared. Every level
gives you five hearts. Music plays continuously; the whoosh sound plays when
you release an arrow, and Fail.mp3 plays when a tap costs a heart.

## Audio credits

See `Music Attributions.txt` for the music and sound-effect credits.

## Files

- `src/main.c` — the game (C11 + SDL2)
- `io.github.DoYouKnowMyNamePlz.OpenArrowPuzzle.yml` — Flatpak manifest
- `Makefile`, desktop file and `metainfo.xml` — build and desktop integration
