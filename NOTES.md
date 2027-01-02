# Notes (link addresses; run-time address = link + 0x400000)

## How it works
`tools/recomp.py` (x86 -> C, one function per guest function) + `runtime/` + `games/NAME.c`; hooks and patches: `tools/games/NAME.py`.
Code reached at an unknown address runs in `runtime/interp.c`. Guest memory is at a fixed host address (`M`).

## Screamer 2 (S2_3DFX.EXE) - verified by disassembly and runs
| Address | What |
|---|---|
| 34768 | race loop: 50c5a waits for 2 ticks of 100 Hz (counter 519ea), 34c3c step + draw, 56578 swap |
| 34a98 | draw; 34954(eax = view) world, 4f658 labels over cars, 4c464 HUD; mirror = view 2, 34c22 |
| 54d2c | set view: eax half width, edx height, ebx centre line |
| 1396cc | pointers to the cameras; record at +a64: 3 angles (11 bit), x y z, 3x3 Q14, transpose |
| 13dacc | list of objects (0 ends; top 2 bits = hidden): +8 x y z, +14 angles, +20 animation |
| 1396d8 | cars, 0xcc0 each, count 151680; +990 -> position |
| b00fc | table column -> x (floats); 7babc.. corners of the culling frustum; f064c 130 Glide thunks |
| 154764 | where the view starts (+3e800: second view of the split screen); 151748 & 40: split screen |
The 100 Hz counter comes from a 120 Hz timer: steps begin 16.7 or 25 ms apart but stand for 20 ms (`tw_tick`).

## Screamer Rally (STRT3FX.EXE) - Screamer 2's engine, `games/engine2.h` serves both
Addresses: `games/rally.c`, `tools/games/rally.py`; most are from ScreamerRally-Recomp's notes (docs/re/strt3fx.md), checked by runs.
`tools/match.py A.EXE B.EXE ADDR...` finds a place of one program in the other.
Differences: the program waits for one tick only (504e2), so the pace is set here: 3 ticks in races (4f780), 2 in menus (4f6de).
Its configuration says it lives in C:\\SR, which is taken for the game's folder. It needs over 16 MB and some 400 DOS memory blocks.
Autopilot for tests: `poke 12977c 0`; one lap: `poke 143714 1`.

## The sound driver's trap (both 3dfx programs)
The HMI driver reads the DMA count in two halves. When the count moved in between, the position seemed to jump back, the driver mixed
"a whole buffer" and cleared 32 bytes behind it: the heap's list broke and the next menu stayed black, now and then. `dma_in` now
hands out both halves of one moment, and `mixer` (tools/games/common.py) limits the length.

## Screamer (STARTH.EXE) - verified by disassembly and runs
| Address | What |
|---|---|
| 1ff14 | race loop: 1fc38 waits for 2 ticks (107f9), 1ff70 step + draw, 2aa98 shows the picture |
| 8ac78 / 81ab0 | camera record -> matrices / draw the object list 106350 (-1 ends) |
| 4c850 | set view, like 54d2c above |
| 121528 | pointer to the picture, 640 x 400, 8 bit; the rasterisers are unrolled for exactly 640 columns |
| 25020 25b10 25d28 102e4 102b0 1075f 107a1 8c160 8c150 | text, sprite, shade, line, run-length picture, flips, clear, painted background |
| 25db0 | CD drive set-up; needs 176 KB of DOS memory given back by the sound driver (`dos_free`) |
Wide picture: three pictures of 640 columns with shifted centres (`wo`), 2D drawing noted and repeated on the window whose edge it
belongs to (`games/screamer1.c`).

## 60 fps (`runtime/tween.c`)
Last two steps' cameras and objects are kept; a frame puts them in between, draws, then memory, registers and the card's state are put
back. No frames in between across camera cuts. Script commands `stats`, `burst N PREFIX`, `steps 1` check it.

Everything that moves must be put at the camera's moment, or it shakes against it: position, angles (`turn`: the short way about one
axis), and a car's parts (record +40: 20 bytes each, table, count, angles, offset). New smoke puffs and tyre marks (list entry's bit 30 goes
off) stay hidden until the step's end. The two steps' object lists must both survive `tw_ready`. Late frames are left out, never squeezed in.
`exact` (engine2.h) works out the corners of a part unrounded; the program puts them on whole columns and lines of 640 x 480.

## Windows
Same generated C, same runtime; what differs is in `runtime/port.h`, `runtime/win.c`, `runtime/gpu_d3d.cpp` (Direct3D 11, the twin of `gpu.m`:
change both) and `win/` (launcher in Win32 and GDI+, the twin of `launcher/`). Made with GCC, which knows `musttail` as well.
* longjmp: the compiler's own pair (`__builtin_setjmp`), as in the Wipeout port; functions that jump are never inlined.
* The game thread draws into a deferred context; the immediate one is shared with the display thread under a lock. The display thread waits for
  the swap chain before it takes the lock, so the game never waits for the display.
* Shift changes gears, so Windows' Sticky Keys question is switched off while the game has the keyboard (`win_keys`) and put back after.
* Tests: `WINE_TEST=DIR tests/run.sh ...` runs the Windows version in CrossOver's Wine, `tests/win_test.sh` the launcher and the package. The test
  area has no screen and no sound (`tests/wine.sh`): Wine drops SDL_VIDEODRIVER and SDL_AUDIODRIVER, so those alone do NOT keep a run quiet.
  `CX_GRAPHICS_BACKEND=wined3d` or `dxvk`; dxmt and d3dmetal need a real screen.
* Checked 2026-12-22: the graphics calls of races recorded on the Mac, drawn by both renderers: 61 pictures, the same but for a few pixels at the
  edges of cut-out textures. NOT checked: a real Windows PC, its display timing, sound by ear, a real controller.

Screamer's road drawing now and then divides wrongly (`divide error`, the result is 0) and then reads a texture far past the end of memory. DOS didn't mind; `stray` (main.c)
puts empty memory there and notes it in the log. Until 2026-12-23 this ended the game in some runs of the intro. Script command `stray 0` does it on purpose.

## Linux
Same generated C, same runtime; what differs is in `runtime/port.h`, `runtime/gpu_gl.c` (OpenGL 3.3, the third twin of `gpu.m`: change all three) and `linux/` (a
launcher that draws itself with stb_truetype, the twin of `win/`). Compiled on the Mac with clang against Ubuntu 22.04's own headers (`linux/sysroot`), so it wants
glibc 2.35 or later; `linux.sh` stops if something newer slips in. SDL3 is inside the programs and opens Wayland, X11, PipeWire... when it runs; `linux.sh` stops if a program needs more than the C library.
* No global name of ours may be one of the C library's: ours would replace it for SDL and Mesa too (`poll` is now `run_irqs`). `linux.sh` checks.
* Upper and lower case differ on Linux disks and not on the Mac's, nor in the folders Docker shares from it: test names on the container's own disk (`linux_desktop.sh` does).
* Two GL contexts that share textures: the game's and the display thread's; fences keep the order. SDL takes a context away when it is given no window, without
  an error (all pictures black), so the game's has a hidden window of its own.
* GNOME draws no title bar for Wayland programs: libdecor does if it is there, else the launcher picks X11 (`title_bars`).
* Tests: `tests/linux.sh` (Ubuntu in Docker without screen or sound; `LINUX_IMAGE` says which: 26.04, or 22.04), `LINUX_TEST=DIR tests/run.sh ...`, `tests/linux_test.sh NAME` (the AppImage on a hidden X11 desktop),
  `tests/launcher_test_linux.cpp`. Graphics there are Mesa's software driver under Rosetta: slow (`SCR_LINES=480`), no measure of a PC. Rosetta refuses the
  AppImage mark in the file's header ("Exec format error"); the test clears it in its copy.
* On 22.04 the tests want `LINUX_OPTS="-e GALLIUM_DRIVER=softpipe"`. Its Mesa 23.2 `llvmpipe` stalls now and then under Rosetta, for seconds or for good, in the first use of
  some shader, a different one each time; `softpipe`, which generates no code, never did, nor `llvmpipe` in 26.04. NOT checked: whether that happens on a real PC without a graphics driver.
* Checked 2026-12-23: the 61 recorded pictures against the Mac's: 0.1 % of pixels differ, at the edges of cut-out textures. NOT checked: a real Ubuntu PC and graphics card,
  Wayland, display timing, sound by ear, a real controller.

## macOS version
Everything is built for macOS 14: `CMakeLists.txt` (games), `app.sh` (launcher), `mac/setup.sh` (SDL3; Homebrew's copy only suits the macOS it was made for).
Using something newer without a check is a compile error, and `app.sh` stops if a part is not marked 14.0. NOT checked: a Mac with macOS 14.

## Upscale 2x (`--upscale`)
xBR level 2, on the Mac as a compute shader, in the other two renderers drawn into the larger texture (change all three), once per texture when it is loaded (`gpu_tex`); the original is kept as the next smaller level. In Screamer the finished picture goes
through it instead (`gpu_image`). Left alone: textures of one colour that fades (`soft`: smoke, dust, shadows; they got rings), smaller than 8 or larger than 1024.
Measured 2026-12-26: 0.1 ms more per frame at most. Time not measured on Windows and Linux.
`tests/upscale.sh PICTURE OUT` puts one picture and one texture through all three and compares: 0.3 % of the pixels differ at most, where two ways are as good as each other.

## RecompLauncher (`recomplauncher.json`)
Follows docs/ADD-SUPPORT.md of github.com/elripalda/RecompLauncher. The file is packed at the top of each version (`win.sh`, `linux.sh`, `release.sh` for the Mac).
* `--play=ID --game=FOLDER` makes our launcher start that game at once, without its window; it checks the folder as always, takes its options from Screamer.ini
  (which it only reads then) and ends with the game's exit code. 20: the game can't be started; the reason is in game.log.
* `RECOMPLAUNCHER_DATA` replaces the folder for saves, settings and log (`SCREAMER_SUPPORT`, for tests, wins). `RECOMPLAUNCHER_MODE=bigpicture`: full screen.
* The games' ids (screamer1, screamer2, rally) must stay: installs and play time there follow them.
* The folder check there is one file name: SCREAM.DAT for Screamer (GOG's cue sheet), as the other two games have a STARTH.EXE as well.
* Settings are the launcher's own keys in Screamer.ini. After changing one, a window size or a game: `tools/recomplauncher_check.py [SCHEMA]`.

## The version for sharing (`share.sh mac|win|linux`, `convert/`): no game code inside
* `convert GAME SOURCE OUT_DIR` makes GAME.code (a library: the converted program) and GAME.bin from the player's copy, once. The programs built with `GAME_LIB`
  (target `open_games`) load them. Clang, lld (LLVM 18, one processor each) and capstone are inside `convert`: no compiler is needed on the player's computer.
* Libraries: `convert/setup.sh LLVM_SOURCE CAPSTONE_SOURCE mac|win|linux`, once each. They end up in build/deps.
* `convert/translate.cpp` is `tools/recomp.py` once more, with the same output byte for byte: change both. `games.cpp`, `headers.cpp` are made by `mkgames.py`.
* `convert/needs/GAME.def`: what a program hands to its converted code. On Windows the library takes it from GAME.exe by name (so the programs cannot be renamed),
  on Linux as scr_NAME, because a program's plain names would take the place of equal ones in SDL and the graphics driver.
* `convert/import.cpp`: folder, Mac app, .cue/.bin (also one file per track), .iso, zip of any. From Rally's CD it puts the installed folder together; what the
  installer would write (SCREAMER.CFG, SETUP.CFG) it writes itself. The game asks for its CD, so an image is needed; an .iso has no music.
* The same files for a copy of any game that lacks them, or that names other folders in SCREAMER.CFG: `installed()` in `runtime/dos.c` writes them to the save folder at every start.
  Without it Screamer 2 stops with "Files damaged. Re-install Screamer." (no SCREAMER.CFG; reported by a player of 1.1), "Run SETUP before." (no SETUP.CFG), or nothing at all (other folders).
* All three games stop at "insert disk" without their CD image. For Rally the converter refuses such a copy, for the other two the launchers do (`no_cd`, `noCD`), also when the game was set up before.
* A copy can hold the game in a folder inside it (GOG's Mac app): `GAME.from` in Converted remembers where, for starts by another launcher that names the copy again.
* The launchers know that they are the shared version by the converter beside them. `--prepare --GAME=COPY` is the set-up step for RecompLauncher.
* Its pictures are drawn by `tools/make_icon.swift`; those in art/ come from the games. `tools/share_check.py` makes sure that nothing from the games is packed.
* Tests: `tests/convert_test.sh DIR`, `tests/share_test.sh mac|win|linux FILE DIR`. All pass for the three finished files (2026-12-30); Linux on 22.04 and 26.04.
* Not checked: a GOG Mac copy, the warning for unsigned programs, macOS before 27, a real PC, RecompLauncher itself (its rules are followed), how fast races are with converted code on Windows and Linux.

## Speed
Measured 2026-12-22 on an M4 Pro, races at 16:9 with `tests/perf.sh DIR` (drawing: one frame in between):
Screamer 5.9 -> 2.7 ms, Screamer 2 1.35 -> 1.0, Rally 2.1 -> 1.4; processor 100% of a core -> about 30, 14 and 16%.
* The programs wait for their next step in tight loops (Screamer 1fc40, Screamer 2 519b5, Rally 504dd): `idle` (hw.c) sleeps there until the
  next timer interrupt, 1 ms at most.
* `HOT` in tools/games/NAME.py: pixel loops that work on registers of their own (`runtime/hot.h`), 2.5 times as fast. Only for functions
  without calls, x87 and segment loads; the translator refuses others. Checked by drawing 7740 frames both ways: memory was the same.
* Memory is copied once per step and put back after each frame. Pictures the 3dfx games write to the frame buffer become one texture each.
* Tried, no use: -O3, -mcpu, copying memory on several cores (0.3 ms less, more processor time in all).

## Audit of 2027-01-01
* Sound (`steer` in `sound.c`): the card's clock is not the computer's, so the speed follows what is queued. Checked with a pretend card with an exact clock, 0.2% off. SDL's own dummy
  driver is of no use for that: it sleeps whole milliseconds, so SDL_AUDIO_DUMMY_TIMESCALE does nothing near 1.
* Looked at, nothing to gain or to fix: menus (10 to 20% of a core), the search in `texture()` (hardly in a profile), textures first used with another mipmap or clamp mode (none in 1.2
  million look-ups), 65,000 damaged zips and CD images given to `convert/import.cpp` (always refused, never a crash; none held a real game).
* NOT checked: a window moved between real displays with different rates (`beat` in `video.c`), the keyboard settings after a real graphics driver reset (`keys_back` in `win.c`).

## Controllers (`runtime/pad.c`)
The input routine (3a2e0 Rally, 3a0a0 Screamer 2, 24da0 Screamer) turns key assignments (6 x 1c: bound, axis?, kind, device, axis,
direction, key) into six values behind them (+a8, 0..3ff: accelerate, brake, left, right, gear up, gear down). `pad_out` adds the controller's when a
race calls it, and marks left/right as an analog stick (kind 0; value > 0 = right, in both) until the next call.
The view button asks for the view after the present one: Screamer 11d2a8 (F1 to F4 = 0 1 2 6, table 101da4; no change while the camera moves),
the others camera +ae4 (Screamer 2: 2 6 4 3, Rally: 2 4 6 3).
`--pad accelerate=rt,brake=lt,gearup=rb,geardown=lb,view=y,extra=x` (these are the original ones; others: a b ls rs back) says which button does what; the launchers keep it
in `[controller]` and swap two actions rather than give one button both. A, B and the right stick's button help out only while no action has them. Menus are fixed (A enter,
B escape), so in menus an action on A or B does nothing, and one held when a race ends counts only once it has been let go.
`--controller ID` uses that one alone (never another, even when it is not connected; a second player is then left with the keyboard). ID: vendor:product, "#2" for the second of a kind in the order
they were connected (`runtime/pad_id.h`), so the same controller can have another ID by cable than by Bluetooth. The Mac and Windows launchers get their list from `GAME --pads`, which prints it again
at each change until its input is closed; the Linux one asks SDL itself. `SCR_PADS=2`: `--pads` tells two made-up ones (tests).
Triggers and buttons count only once they have been seen let go: some controllers report a trigger as pulled for good.

## Logs
`--log FILE` keeps the logs of the last five runs beside it (game-1.log is the newest); each starts with the game and the time. The launchers add their own reason at the end.

## Tests (hidden and muted)
`tests/run.sh GAME SECONDS OUT` (script on stdin; helpers in `tests/nav.sh`), `tests/flicker.py`, `tests/strip.py` (the same part of pictures in a row: look at these), `tests/wiggle.py` (cars as the camera sees them), script command
`pad CONTROL VALUE` (a made-up controller), `tests/app_test.sh APP OUT`.
The tests' clock leaves out time spent waiting for the processor (`SCR_CALM`; `CALM= tests/run.sh` for the real one).
At `SPEED=3` Screamer's own clock limit makes the race run slower than the script: measure at speed 1.

## Not checked
Real window and full screen (display beat, 120 Hz), a real gamepad, sound by ear, Screamer 2's split screen, network play.
