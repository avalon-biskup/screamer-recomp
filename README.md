# Screamer, Screamer 2 and Screamer Rally for macOS, Windows and Linux

Native versions for Apple Silicon, 64-bit Windows and 64-bit Linux of the three DOS racing games, made by static recompilation: the programs in your own copies are
translated to C and compiled, and a small runtime stands in for DOS, the sound card, the CD drive and the 3dfx card.

* **Launcher** with a choice of game, window or full screen, window shape and size.
* **Widescreen** (16:10, 16:9, 21:9 or the screen's own shape): races show more of the track at the sides, nothing is stretched;
  the HUD moves to the edges. Menus and painted screens stay 4:3.
* **60 frames a second** in races. The games calculate 50 steps a second at most; the frames shown are drawn between two steps (Rally: 33 steps, its cars
  skid about with more),
  so speed, handling and lap times are the original's. The picture is about one step (0.02 s) later than without.
* Screamer 2 and Screamer Rally run their 3dfx versions, at 1440 lines. Screamer is drawn by its own software renderer at 640 x 400.
* Both options can be switched off for the games as they were.

Needs the GOG releases of the first two (`STARTH.EXE`, `S2_3DFX.EXE`) and the 3dfx program of Rally (`STRT3FX.EXE`, the same on all its CDs, whatever
the language); other versions are refused. Rally plays its music from a CD image with a `.cue` file in its folder. They are only read. Settings, saves and records go
to `~/Library/Application Support/Screamer`, the log to `~/Library/Logs/Screamer`.

## Keys
Arrows: steer, accelerate, brake. Gears by hand: right Shift up, left Shift down (Ctrl and Alt work as in the original, but macOS
keeps Ctrl+arrows for itself). Esc: menu. Cmd+Return: full screen. Cmd+Q: quit.

| | Screamer | Screamer 2 and Rally |
|---|---|---|
| View | F1 to F4 | F1 to F4 |
| CD player | P | in the Esc menu |
| Mirror | | M |

**Controllers** (Xbox, PlayStation, Switch and others) work at once, also when connected during the game. In a race the left stick steers
and the triggers accelerate (right) and brake (left) by as much as you move them; A and B are full throttle and full brake, the shoulder buttons
change gear (left down, right up), Y or a click on the right stick changes the view, X is the mirror (Screamer 2, Rally), Start pauses. In menus: stick or
cross, A to choose, B to go back. The controller used last plays; with two players on one screen, the one used first is player 1.

Two players on one screen (Rally: Multiplayer in the main menu): the second drives with W, X, A, D and changes gear with 1 and 2.

## Building
Xcode command line tools, CMake, `brew install sdl3`, Python 3 with `capstone`. The game folders `Screamer`, `Screamer 2` and `Screamer Rally` are expected
in the folder that `SCREAMER_GAMES` names (without it: `../../../RECOMP/_DISCS`).

    ./build.sh          # translate and compile
    ./play.sh 2         # play without the launcher
    ./app.sh DEST       # put Screamer.app together

`gen/`, `build/`, `art/` and the app contain code and pictures from the games: private, never to be shared.

## Windows
`./win.sh DEST` makes `Screamer for Windows` and a zip of it on the Mac: `Screamer.exe` (the launcher) and `program/` with the games, for 64-bit
Windows 10 (1903 or later) and 11. It needs Homebrew's `mingw-w64` and the `x86_64-w64-mingw32` folder of SDL3's MinGW package as `win/sdl3`.
Game folders are found beside `Screamer.exe` or chosen in the launcher. Settings, saves and the log go to `%APPDATA%\Screamer`;
Alt+Enter is full screen. The folder is as private as the app.

## Linux
`./linux.sh DEST` makes `Screamer-x86_64.AppImage` on the Mac: one file for Ubuntu 26.04 (64-bit Intel or AMD) that needs nothing installed. Copy it to the PC, allow it to run
(right-click, Properties, "Executable as Program", or `chmod +x`) and open it. Game folders are found beside the file or chosen in the launcher; file names may be in
capitals or not. Settings, saves and the log are in `~/.local/share/Screamer`; Alt+Enter is full screen. It uses the graphics driver that Ubuntu has (OpenGL 3.3).
If it can't start itself, `./Screamer-x86_64.AppImage --appimage-extract-and-run` does without the system's FUSE. The file is as private as the app.
Building needs Homebrew's `llvm@18`, `lld` and `squashfs`, and once `linux/setup.sh` (Docker) for Ubuntu's headers and SDL3.

## Thanks
[ScreamerRally-Recomp](https://github.com/Rick-Barber/ScreamerRally-Recomp) (GPL-3.0) was the guide for the engine's object and camera
records, for frames between steps, for the addresses in Rally's program and for how its Glide calls are to be read. No code of it is included.
