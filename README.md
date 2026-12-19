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
| Toggle grid lines | Small `#` box at top-right, `G` |
| Zoom | Mouse wheel, `+` / `-` |
| Pause menu | `Esc`, `P` |
| Restart level | `R` |
| Previous / next level | `<` / `>` or arrow keys |
| Quit | `Q` |


## Audio credits

Game music: DoYouKnowMyNamePlz

dbsound-short-simple-whoosh Sound Effect by Aleksandar
Pixabay: https://pixabay.com/users/fixtheaudio-46267576/

film-special-effects-failed-red_circle by u_3bsnvt0dsu
Pixabay: https://pixabay.com/users/u_3bsnvt0dsu-48554563/

## Files

- `src/main.c` — the game (C11 + SDL2)
- `io.github.DoYouKnowMyNamePlz.OpenArrowPuzzle.yml` — Flatpak manifest
- `Makefile`, desktop file and `metainfo.xml` — build and desktop integration
