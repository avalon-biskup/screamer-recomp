<div align="center">

<img src="docs/header.jpg" alt="Screamer, Screamer 2 and Screamer Rally" width="100%">

# Screamer Recomp

**Screamer, Screamer 2 and Screamer Rally, wider, smoother, and at home on a modern computer.**<br>
Three DOS racing classics turned into real macOS, Windows and Linux programs. No DOSBox, no emulator, one launcher.

![macOS 14+](https://img.shields.io/badge/macOS-14%2B%20·%20Apple%20silicon-1f6feb?style=flat-square&logo=apple)
![Windows](https://img.shields.io/badge/Windows-10%20and%2011%20·%2064--bit-0078d4?style=flat-square)
![Linux](https://img.shields.io/badge/Linux-Ubuntu%2022.04+%20·%20x86--64-e95420?style=flat-square&logo=ubuntu&logoColor=white)
![60 fps](https://img.shields.io/badge/races-60%20fps-2ea043?style=flat-square)
![Widescreen](https://img.shields.io/badge/widescreen-up%20to%2021%3A9-8957e5?style=flat-square)

<a href="https://recomplauncher.com/game/screamer-recomp"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

[At a glance](#-at-a-glance) · [Before and after](#-before-and-after) · [What's new](#-what-was-added) · [Get started](#-get-started) · [Controls](#-controls) · [Build it](#-build-it-yourself) · [Credits](#-built-on-the-work-of-others)

</div>

<br>

<p align="center">
  <img src="docs/screamer2-wide.jpg" alt="Screamer 2 in widescreen" width="49%">
  <img src="docs/rally-wide.jpg" alt="Screamer Rally in widescreen" width="49%">
</p>

## ✨ At a glance

| | |
|---|---|
| 🖥️ **True widescreen** | 16:9, 16:10 or your screen's own shape, even 21:9: you see more of the track, and nothing is stretched |
| 🎞️ **Smooth 60 fps races** | Up from 50 steps a second at most, 33 in Rally, with the original speed, handling and lap times |
| 🔍 **1440 lines instead of 480** | Screamer 2 and Rally run their 3dfx versions at three times the original resolution, each way |
| ✨ **Upscale 2x** (experimental) | An optional filter redraws textures at twice their size, with cleaner letters, stripes and slanting edges |
| 🎮 **Modern controllers** | Analog steering, triggers that accelerate and brake by as much as you press them, and buttons you can change |
| 🏁 **One launcher, three games** | Choose the game, the window and the options, then play |
| 🍎🪟🐧 **macOS, Windows and Linux** | Native programs, with nothing else to install |
| 📀 **Bring your own copy** | Choose your GOG game or CD image, and the launcher sets it up in about a minute |
| 🕹️ **Or just like in the nineties** | Switch widescreen and 60 fps off to get the original 4:3 picture and pace |

## 📸 Before and after

The same moment of the same race in both: the original 4:3 picture on the left, this version in 16:9 on the right.

**Screamer:** more of the city on both sides, with the dashboard moved out to the edges

<p align="center">
  <img src="docs/screamer-before.jpg" alt="Screamer, before: 4:3" width="42%">
  <img src="docs/screamer-after.jpg" alt="Screamer, after: 16:9" width="56%">
</p>

**Screamer 2:** a wider view of the start, and clean edges instead of jagged ones

<p align="center">
  <img src="docs/screamer2-before.jpg" alt="Screamer 2, before: 4:3" width="42%">
  <img src="docs/screamer2-after.jpg" alt="Screamer 2, after: 16:9" width="56%">
</p>

**Screamer Rally:** more of the village on both sides, and a sharper picture into the distance

<p align="center">
  <img src="docs/rally-before.jpg" alt="Screamer Rally, before: 4:3" width="42%">
  <img src="docs/rally-after.jpg" alt="Screamer Rally, after: 16:9" width="56%">
</p>

### Up close

<table align="center">
  <tr><th></th><th>Before</th><th>After</th></tr>
  <tr>
    <td><b>Screamer 2</b></td>
    <td><img src="docs/screamer2-closeup-before.jpg" alt="Screamer 2 close-up, before" width="380"></td>
    <td><img src="docs/screamer2-closeup-after.jpg" alt="Screamer 2 close-up, after" width="380"></td>
  </tr>
  <tr>
    <td><b>Screamer Rally</b></td>
    <td><img src="docs/rally-closeup-before.jpg" alt="Screamer Rally close-up, before" width="380"></td>
    <td><img src="docs/rally-closeup-after.jpg" alt="Screamer Rally close-up, after" width="380"></td>
  </tr>
</table>

<p align="center"><sub>Before: this program with every improvement off, at the games' own resolution (640x400 for Screamer, 640x480 for the others).
After: 16:9, with 1440 lines in Screamer 2 and Rally. Click a picture to see it full size.</sub></p>

## 🎨 What was added

### Widescreen that shows more

The picture is not stretched or cropped: the games draw extra track at the sides, and the speedometer, lap times and position
move out to the edges. It goes all the way to 21:9.

<p align="center"><img src="docs/ultrawide.jpg" alt="A race in 21:9" width="100%"></p>

Menus and painted screens keep their original 4:3 shape.

### Smooth 60 fps

The games calculate at most 50 steps a second, and Rally 33. Speeding that up would change how the cars drive, so the games
keep their own pace and extra pictures are drawn in between, with the camera, cars, wheels and objects at the right place for that
moment. Movement is smoother, while speed, handling and lap times stay the original's.

### Upscale 2x (experimental)

> **Experimental:** it is off by default, and some textures may not look right. Its speed has not been measured on real Windows and Linux
> computers. If something looks wrong or runs slowly, switch it off.

Switch it on in the launcher and each texture in Screamer 2 and Rally is redrawn at twice its size as it loads, by an xBR filter running on
the graphics chip. Jagged letters, car stripes and slanting edges come out clean. Screamer has no separate textures to
work on, so there the whole picture is redrawn.

### Modern controllers

Xbox, PlayStation, Switch and other controllers work as soon as you connect them, even in the middle of a race. The left stick steers and
the triggers accelerate and brake, all gradually. Menus work from the controller too.

Would you rather accelerate with a button, or change gear with the triggers? **Controller…** in the launcher lets you choose the button for
each action. Several controllers connected? Pick the one to play with on the same page, and the game ignores the others.

### Faster and more solid

- **Light on the computer:** a race takes about 30 % of one processor core for Screamer, and 15 % for the other two (on an M4 Pro).
- **An old crash, avoided:** Screamer's road drawing sometimes reads far outside its memory. DOS didn't mind; a modern system stops
  the program. It now carries on.
- **Black menus, avoided:** the original sound driver could damage the game's memory and leave the next menu black. Not any more.

## 🎛️ One launcher for all three

<img src="docs/launcher.png" alt="The launcher" width="54%" align="right">

**Pick a game.** Each one remembers its own folder.

**Window or full screen**, in the shape and size you like.

**Widescreen races**, **60 frames a second** and **Upscale 2x** (experimental) each have their own switch.

**Controller…** is where you choose your controller and change its buttons.

Your settings are kept for next time, and you come back to the launcher after each game.

The games' own files are only read, never changed. Saves and records are kept apart from them.

<br clear="right">

## 🚀 Get started

> [!IMPORTANT]
> **Bring your own games.** Nothing from them is in the downloads. The launcher makes the program from your own copy, once, in about a
> minute. **Install a GOG game first:** the launcher cannot open an installer such as a GOG `.pkg` or `.exe`.

### 1. Download

From the **[releases page](https://github.com/avalon-biskup/screamer-recomp/releases/latest)**:

| | 🍎 macOS | 🪟 Windows | 🐧 Linux |
|---|---|---|---|
| **File ending in** | `macos-arm64.zip` | `windows-x64.zip` | `linux-x86_64.AppImage` |
| **Needs** | Apple silicon, macOS 14 or later | 64-bit Windows 10 (1903 or later) or 11 | 64-bit PC, Ubuntu 22.04 or later (or another Linux with glibc 2.35), OpenGL 3.3 |
| **Open** | `Screamer.app` | `Screamer.exe`, keeping the `program` folder beside it | The file itself, after allowing it to run as a program in its *Properties* |
| **Settings, saves, converted games** | `~/Library/Application Support/Screamer` | `%APPDATA%\Screamer` | `~/.local/share/Screamer` |
| **Logs** (the last six games) | `~/Library/Logs/Screamer` | same folder | same folder |

The programs are not signed, so your computer may warn you the first time:

- **macOS:** try to open it once, then choose *Open Anyway* in *System Settings → Privacy & Security*.
- **Windows:** *More info*, then *Run anyway*.
- **Linux:** if the AppImage does not start, start it in a terminal with `--appimage-extract-and-run` after its name.

### 2. Choose your copy

| Game | Which release | What to choose |
|---|---|---|
| **Screamer** | **GOG** | The installed game (its folder, or the Mac app), or a zip of it |
| **Screamer 2** | **GOG** | The installed game (its folder, or the Mac app), or a zip of it |
| **Screamer Rally** | The original **CD**, in any language | An image of the CD (`.cue` with its `.bin`, or `.iso`), a zip of it, or the installed game's folder with the image inside |

Give it the whole game: all three ask for their CD, which GOG puts in the game's folder (`SCREAM.GOG` and `SCREAM.DAT`, or `GAME.GOG` and
`GAME.DAT`). The launcher checks your copy and refuses other versions, including the versions of Rally made for other graphics cards. Rally always
needs its CD image, and its music plays only from a `.cue` image: an `.iso` has none.

### 3. Play

Press **Set Up**, wait for the bar, choose your options and press **Play**. Your copy is only read, never changed. Keep it where it is: the
games still read their tracks, cars and music from it.

### With RecompLauncher

Screamer Recomp is [on RecompLauncher](https://recomplauncher.com/game/screamer-recomp), which installs it and keeps it up to date. Each game
asks for your copy once, is set up, and then starts without this project's launcher. Saves, settings and the log are kept in the
`recompdata` folder beside the program. This follows their rules, but has not been tried inside RecompLauncher by this project yet.

## 🎮 Controls

| | Keyboard | Controller |
|---|---|---|
| **Steer** | Left and Right arrows | Left stick |
| **Accelerate, brake** | Up and Down arrows | Right and left trigger, or A and B for full power |
| **Gears by hand** | Right Shift up, left Shift down | Right and left shoulder button |
| **Change view** | F1 to F4 | Y, or click the right stick |
| **Mirror** (Screamer 2, Rally) | M | X |
| **CD player** | P in Screamer, Esc menu in the others | X in Screamer |
| **Menu, pause** | Esc | Start |
| **Full screen** | Cmd+Return on a Mac, Alt+Enter elsewhere | |

These are the original buttons: all but the left stick and Start can be changed in the launcher. In menus, A chooses and B goes back.

Two players can share one screen (in Rally: *Multiplayer* in the main menu). The second drives with W, X, A and D, and changes gear with 1 and 2. With two
controllers, the one used first is player 1.

## 📋 Good to know

- **Windows and Linux** have not been tested on a real PC yet, only in CrossOver and in emulated Ubuntu 22.04 and 26.04, where all three games run.
- **Your copy:** tested with the GOG games for Windows, and with Rally's French CD. The Mac app from GOG has not been tested.
- **macOS:** every part is built for macOS 14, but it has only been run on macOS 27 so far.
- **Screamer** does not use a 3dfx version. It gets widescreen and 60 fps, but keeps its own 400-line picture.
- **60 fps** covers the races. The picture is about 0.02 seconds later than without it.
- **Network play** and Screamer 2's split screen have not been tested.

## 🔧 Build it yourself

This repository holds the translator, the runtime, the launchers and the build scripts. How everything works, down to the addresses in the
games, is in **[NOTES.md](NOTES.md)**.

Everything is built on a Mac, with the Xcode command line tools, CMake and Python 3 with `capstone`. Put the installed
games in one folder, as `Screamer`, `Screamer 2` and `Screamer Rally`, and name that folder in `SCREAMER_GAMES`.

```bash
export SCREAMER_GAMES="$HOME/Games"
./mac/setup.sh SDL3-3.4.22.tar.gz   # once: SDL3 for macOS 14
./build.sh          # translate and compile the three games
./app.sh DEST       # Screamer.app, for macOS
./win.sh DEST       # Screamer for Windows, and a zip of it
./linux.sh DEST     # Screamer-x86_64.AppImage
```

These hold code from your games, ready to play. The downloads, which hold none, are made like this:

```bash
convert/setup.sh LLVM CAPSTONE mac   # once for each of mac, win and linux: the compiler that goes inside
./share.sh mac DEST                  # or win, or linux
./release.sh VERSION                 # all three
```

The SDL3 source is on [its releases page](https://github.com/libsdl-org/SDL/releases), and so are those of [LLVM](https://github.com/llvm/llvm-project/releases/tag/llvmorg-18.1.8) (18.1.8) and [Capstone](https://github.com/capstone-engine/capstone/releases).

`./play.sh 1`, `2` or `rally` starts a game without the launcher.

<details>
<summary><b>What Windows and Linux need as well</b></summary>
<br>

| For | What |
|---|---|
| **Windows** | Homebrew's `mingw-w64`, and the `x86_64-w64-mingw32` folder of SDL3's MinGW package as `win/sdl3` |
| **Linux** | Homebrew's `llvm@18`, `lld` and `squashfs`, and `linux/setup.sh` run once (needs Docker) for Ubuntu's headers and SDL3 |

</details>

> [!WARNING]
> `gen/`, `build/`, `art/` and what `app.sh`, `win.sh` and `linux.sh` make contain code and pictures from the games. Keep them to yourself. Only
> the files from `share.sh` are free of them.

<details>
<summary><b>How it works, in short</b></summary>
<br>

The programs in your own copies are translated from DOS machine code to C, then compiled for your computer. The downloads carry a small
compiler that does this on your own computer. A small runtime
stands in for DOS, the sound card, the CD drive and the 3dfx card, and draws with Metal on macOS, Direct3D 11 on Windows and OpenGL on
Linux.

</details>

## 🧱 Built on the work of others

**[ScreamerRally-Recomp](https://github.com/Rick-Barber/ScreamerRally-Recomp)** by Rick Barber (GPL-3.0) showed the way for Rally. It was the guide for
the engine's camera and object records, for drawing pictures between steps, for most of the addresses in Rally's program and for how the 3dfx
calls are to be read. None of its code is included.

| Project | What it does here |
|---|---|
| [SDL3](https://www.libsdl.org) | Windows, sound and controllers |
| [Capstone](https://www.capstone-engine.org) | Reads the games' machine code for the translator |
| [LLVM, Clang and LLD](https://llvm.org) | Compile the translated games on your computer |
| [stb](https://github.com/nothings/stb) and [Roboto](https://github.com/googlefonts/roboto-classic) | Pictures and text in the Linux launcher |
| [AppImage runtime](https://github.com/AppImage/type2-runtime) | Makes the Linux version a single file |

**Made for this project:** Screamer and Screamer 2 support, widescreen, 60 fps, controller support, the three launchers, and the macOS,
Windows and Linux versions.

## 📄 Licence

The code of this project is under the [GNU General Public License, version 3](LICENSE). The parts made by others (LLVM, Capstone, SDL, stb, Roboto) keep
their own licences. The games are not covered: their code, data, names and pictures belong to their owners, and so does what is made from
your copy.

---

<div align="center">
<sub>A fan project, not made or approved by the makers of Screamer. The games, their names and their artwork, including the pictures on this page, belong to their
owners.</sub>
</div>
