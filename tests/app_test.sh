#!/bin/zsh
# app_test.sh APP OUTDIR: the launcher's checks and a hidden, muted run of both games inside a copy of the packaged app
cd "${0:A:h:h}"; app=${1:A} o=$2; mkdir -p "$o/copy" "$o/support"; ditto "$app" "$o/copy/Screamer.app"
xcrun swiftc -D LAUNCHER_TEST -swift-version 5 -parse-as-library -target arm64-apple-macos14.0 launcher/*.swift tests/launcher_test.swift -o "$o/copy/Screamer.app/Contents/MacOS/LauncherTest" || exit 1
. tests/nav.sh; { echo "0 speed 3"; race; echo "29000 shot $o/race.bmp"; echo "30000 quit x"; } > "$o/script"
SCR_PADS=2 SCREAMER_SUPPORT="$o/support" SCREAMER_ARGS="--mute --script $o/script" SDL_VIDEODRIVER=dummy SCR_ALARM=60 "$o/copy/Screamer.app/Contents/MacOS/LauncherTest" "$o" "${SCREAMER_GAMES:-${PWD:h:h:h}/RECOMP/_DISCS}"
