#!/bin/zsh
# win.sh [build | DEST_DIR]: compiles the Windows version on this Mac (Homebrew mingw-w64; SDL3's MinGW files in win/sdl3).
# "build" only compiles; otherwise "Screamer for Windows" and a zip of it are put together in DEST_DIR (default: build/).
set -e; cd "${0:A:h}"; b=build/win; mkdir -p $b
if [[ ! -f win/icon.ico || art/icon.png -nt win/icon.ico ]]; then i=$(mktemp -d build/ico.XXXXXX); for n in 16 32 48 64 128 256; do sips -z $n $n art/icon.png --out $i/$n.png >/dev/null; done; python3 tools/ico.py $i win/icon.ico; rm -r -- "${i:?}"; fi
[[ -f win/sdl3/bin/SDL3.dll ]] || { echo "win/sdl3 is missing: the x86_64-w64-mingw32 folder of SDL3-devel-3.x-mingw.tar.gz"; exit 1; }
cmake -S . -B $b -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=x86_64 -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres > $b/build.log 2>&1 && cmake --build $b -j10 >> $b/build.log 2>&1 || { grep -E 'error|undefined' $b/build.log | head -20; tail -3 $b/build.log; exit 1; }
cp -u win/sdl3/bin/SDL3.dll $b/ 2>/dev/null || cp win/sdl3/bin/SDL3.dll $b/
[[ ${1:-} = build ]] && exit 0
dest=${1:-build}; new=$(mktemp -d build/win.XXXXXX); d="$new/Screamer for Windows"; mkdir -p "$d/program"
cp $b/launcher.exe "$d/Screamer.exe"; cp $b/{screamer1,screamer2,rally}.exe $b/{screamer1,screamer2,rally}.bin win/sdl3/bin/SDL3.dll "$d/program/"; cp win/sdl3/LICENSE.txt "$d/program/SDL3-LICENSE.txt"
x86_64-w64-mingw32-strip "$d/Screamer.exe" "$d"/program/{screamer1,screamer2,rally}.exe
cp recomplauncher.json "$d/"; sed 's/$/\r/' win/README.txt > "$d/README.txt"; touch "$d/program/.screamer-recomp"; xattr -cr "$d"
if x86_64-w64-mingw32-objdump -p "$d/Screamer.exe" "$d"/program/*.exe | awk '/DLL Name/{print $3}' | sort -u | grep -iE 'libgcc|libstdc|winpthread'; then echo "still needs MinGW's own DLLs"; exit 1; fi
mkdir -p "$dest"; out="$dest/Screamer for Windows"      # only ever replaces a folder made by this script; anything else in it (game folders) is moved over
if [[ -e "$out" ]]; then [[ -f "$out/program/.screamer-recomp" ]] || { echo "$out is something else: left alone"; exit 1; }; for f in "$out"/*(DN); do [[ ${f:t} = (Screamer.exe|README.txt|recomplauncher.json|program|.DS_Store) ]] || mv "$f" "$d/"; done; mv "$out" "$new/old"; fi
(cd "$new"; zip -qrX new.zip "Screamer for Windows/Screamer.exe" "Screamer for Windows/README.txt" "Screamer for Windows/recomplauncher.json" "Screamer for Windows/program"); mv "$new/new.zip" "$out.zip"; mv "$d" "$out"; rm -r -- "${new:?}"; echo "$out"
