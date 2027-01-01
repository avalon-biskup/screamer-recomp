#!/bin/zsh
# share_test.sh mac|win|linux FILE OUTDIR: a finished file of share.sh, unpacked as a player does, unseen and muted: what is inside, its launcher, each game converted and raced,
# the set-up step as RecompLauncher starts it, and starting a game without the window. win: see wine.sh; linux: see linux.sh (OUTDIR inside $LINUX_TEST).
cd "${0:A:h:h}"; sys=$1 file=${2:A} o=$3; mkdir -p "$o/support" "$o/data"; o=${o:A}; games=${SCREAMER_GAMES:-${PWD:h:h:h}/RECOMP/_DISCS}; c="$o/Édition à deux"; mkdir -p "$c"
. tests/nav.sh; { echo "0 speed 3"; race; echo "29000 shot $o/race.bmp"; echo "30000 quit x"; } > "$o/script"
mkdir -p "$o/No CD/"{GFX,DATA,CONFIG}; cp "$games/Screamer/STARTH.EXE" "$games/Screamer/SCREAM.DAT" "$o/No CD/"     # the sheet, but not its image
bad(){ echo "BAD: $*"; exit 1; }
# after $1 = the launcher without its window: set up twice (the second time it only says so), a wrong copy, then a game
direct(){ local pre=$1; shift; "$@" --prepare "--screamer1=${pre}$games/Screamer" --screamer2= "--rally=${pre}$games/Screamer Rally/CD.cue" > $o/prepare.log 2>&1 || bad "set-up: $(tail -2 $o/prepare.log)"; [[ $(grep -c '^progress 0' $o/prepare.log) -gt 5 && $(tail -1 $o/prepare.log | tr -d '\r') = "progress 1 Already built" ]] || bad "set-up says $(tail -1 $o/prepare.log)"
    "$@" --prepare "--screamer1=${pre}$games/Screamer" "--rally=${pre}/not/there.iso" > $o/again.log 2>&1 || bad "second set-up"; [[ $(tr -d '\r' < $o/again.log) = "progress 1 Already built" ]] || bad "second set-up says $(<$o/again.log)"
    "$@" --prepare "--screamer2=${pre}$games/Screamer" > $o/wrong.log 2>&1; [[ $? = 20 ]] && grep -q '^wrong-input screamer2 .*no Screamer 2' $o/wrong.log || bad "wrong copy: $(<$o/wrong.log)"
    "$@" --prepare "--screamer1=${pre}$o/No CD" > $o/nocd.log 2>&1; [[ $? = 20 ]] && grep -q '^wrong-input screamer1 .*CD image is missing' $o/nocd.log || bad "no CD image: $(<$o/nocd.log)"
    "$@" --play=screamer1 "--game=${pre}$o/No CD" > $o/nocd.log 2>&1; [[ $? = 20 ]] && grep -q 'CD image is missing' $o/nocd.log || bad "no CD image, when playing: $(<$o/nocd.log)"
    "$@" --play=rally "--game=${pre}$games/Screamer Rally/CD.cue" > $o/direct.log 2>&1 || bad "without the window: $? $(<$o/direct.log)"; echo "set up and started without the window: ok"; }
export SCR_ALARM=90
case $sys in
mac) unzip -q "$file" -d "$c"; python3 tools/share_check.py "$c" || exit 1; m="$c/Screamer.app/Contents/MacOS"; codesign --verify --deep --strict "$c/Screamer.app" || exit 1
    xcrun swiftc -D LAUNCHER_TEST -swift-version 5 -parse-as-library -target arm64-apple-macos14.0 launcher/*.swift tests/share_test.swift -o "$o/ShareTest" || exit 1
    ditto "$c/Screamer.app" "$o/copy/Screamer.app"; cp "$o/ShareTest" "$o/copy/Screamer.app/Contents/MacOS/"; export SDL_VIDEODRIVER=dummy SCREAMER_ARGS="--mute --script $o/script"
    SCREAMER_SUPPORT="$o/support" "$o/copy/Screamer.app/Contents/MacOS/ShareTest" "$o" "$games" || exit 1; export RECOMPLAUNCHER=1 RECOMPLAUNCHER_DATA="$o/data"; direct "" "$m/Launcher" ;;
win) unzip -q "$file" -d "$c"; python3 tools/share_check.py "$c" || exit 1; d="$c/Screamer for Windows"; cp build/win/share_test.exe "$d/"; . tests/wine.sh; export SDL_VIDEODRIVER=dummy SCREAMER_ARGS="--mute --script $o/script"
    SCREAMER_SUPPORT="Z:$o/support" wine "$d/share_test.exe" "Z:$o" "Z:$games" || exit 1; export RECOMPLAUNCHER=1 RECOMPLAUNCHER_DATA="Z:$o/data"; direct Z: $CX/bin/wineloader "$d/Screamer.exe" ;;
linux) . tests/linux.sh; cp "$file" "$c/s.AppImage"; printf '\0\0\0' | dd of="$c/s.AppImage" bs=1 seek=8 conv=notrunc 2>/dev/null     # see linux_test.sh
    lx -w "$c" -- ./s.AppImage --appimage-extract > /dev/null || exit 1; python3 tools/share_check.py "$c/squashfs-root" || exit 1; b="$c/squashfs-root/usr/bin"; cp build/linux/share_test "$b/"; e=(-e SCR_ALARM=90 -e "SCREAMER_ARGS=--mute|--script|$o/script")
    lx $e -e SCREAMER_SUPPORT="$o/support" -- "$b/share_test" "$o" "$games" || exit 1
    direct "" "${D[@]}" run --rm --network none --platform linux/amd64 -v $LT:$LT -v "${LG}:${LG}:ro" -e SDL_VIDEODRIVER=offscreen -e SDL_AUDIODRIVER=dummy -e XDG_RUNTIME_DIR=/tmp -e RECOMPLAUNCHER=1 -e RECOMPLAUNCHER_DATA="$o/data" $e ${LINUX_IMAGE:-screamer-test} "$c/squashfs-root/AppRun" ;;
esac
echo "share_test $sys: ok"
