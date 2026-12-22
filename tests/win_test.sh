#!/bin/zsh
# win_test.sh DIR OUTDIR: the Windows launcher's checks and a hidden, muted run of all games inside a copy of "Screamer for Windows".
# Needs CrossOver and WINE_TEST (see wine.sh). An accent in the folder's name is part of the test.
cd "${0:A:h:h}"; dir=${1:A}; mkdir -p "$2"; o=${2:A}; c="$o/Édition"; mkdir -p "$c" "$o/support"; cp -R "$dir/" "$c/"; cp build/win/launcher_test.exe "$c/"
. tests/wine.sh; . tests/nav.sh; { echo "0 speed 3"; race; echo "29000 shot $o/race.bmp"; echo "30000 quit x"; } > "$o/script"
SCREAMER_SUPPORT="Z:$o/support" SCREAMER_ARGS="--mute --script $o/script" SDL_VIDEODRIVER=dummy SCR_ALARM=60 wine "$c/launcher_test.exe" "Z:$o" "Z:${SCREAMER_GAMES:-${PWD:h:h:h}/RECOMP/_DISCS}"
