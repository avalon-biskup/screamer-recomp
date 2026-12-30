#!/bin/zsh
# share.sh mac|win|linux [DEST_DIR]: the version for sharing, without any code, data or picture from the games (default: build/share).
# Each player's copy is converted on their own computer (convert/). First: convert/setup.sh, and win.sh / linux.sh must be able to build.
set -e; cd "${0:A:h}"; sys=${1:?mac, win or linux}; dest=${2:-build/share}; mkdir -p "$dest" build/launcher; dest=${dest:A}; art=build/shared-art
[[ -f $art/icon.png && $art/icon.png -nt tools/make_icon.swift ]] || swift tools/make_icon.swift $art; convert/build.sh $sys > /dev/null; python3 tools/recomplauncher_check.py
new=$(mktemp -d build/share.XXXXXX); new=${new:A}; trap 'rm -r -- "${new:?}"' EXIT
licences(){ mkdir -p "$1"; cp LICENSE "$1/Screamer-Recomp-GPL-3.0.txt"; cp build/deps/src/llvm/LICENSE.TXT "$1/LLVM.txt"; cp build/deps/capstone/LICENSE.TXT "$1/Capstone.txt"; cp $2 "$1/SDL3.txt"; }
make(){ local b=$1; shift; cmake -S . -B $b "$@" > $new/log 2>&1 && cmake --build $b -j${JOBS:-6} --target open_games $T >> $new/log 2>&1 || { grep -E 'error|undefined' $new/log | head; tail -3 $new/log; exit 1; }; }
T=()
case $sys in
mac)
    make build; xcrun swiftc -O -swift-version 5 -parse-as-library -target arm64-apple-macos14.0 launcher/*.swift -o build/launcher/Launcher
    b="$new/Screamer.app/Contents"; mkdir -p "$b/MacOS" "$b/Resources" "$b/Frameworks"; licences "$b/Resources/Licences" mac/sdl3/LICENSE.txt
    grep -v GameFolders res/Info.plist | sed "s#</dict>#	<key>ConverterStamp</key><string>$(<build/convert/convert.stamp)</string>\\
</dict>#" > "$b/Info.plist"; plutil -lint -s "$b/Info.plist"; cp build/launcher/Launcher build/convert/convert "$b/MacOS/"; cp $art/header-*.jpg "$b/Resources/"
    lib=$(otool -L build/open/screamer1 | awk '/libSDL3/{print $1}'); cp -L "$lib" "$b/Frameworks/libSDL3.0.dylib"; chmod u+w "$b/Frameworks/libSDL3.0.dylib"; install_name_tool -id @rpath/libSDL3.0.dylib "$b/Frameworks/libSDL3.0.dylib" 2>/dev/null
    for g in screamer1 screamer2 rally; do cp build/open/$g "$b/MacOS/"; install_name_tool -change "$lib" @executable_path/../Frameworks/libSDL3.0.dylib "$b/MacOS/$g" 2>/dev/null; done
    s="$new/AppIcon.iconset"; mkdir "$s"; for n in 16 32 128 256 512; do sips -z $n $n $art/icon.png --out "$s/icon_${n}x$n.png" >/dev/null; sips -z $((n*2)) $((n*2)) $art/icon.png --out "$s/icon_${n}x$n@2x.png" >/dev/null; done; iconutil -c icns "$s" -o "$b/Resources/AppIcon.icns"
    xattr -cr "$new/Screamer.app"; for f in "$b"/Frameworks/*.dylib "$b"/MacOS/*; do codesign -f -s - "$f" 2>/dev/null; done; codesign -f -s - "$new/Screamer.app" 2>/dev/null; codesign --verify --deep --strict "$new/Screamer.app"
    for f in "$b"/MacOS/* "$b"/Frameworks/*; do m=$(vtool -show-build "$f" | awk '/minos/{print $2}'); [[ $m = 14.0 ]] || { echo "${f:t} is for macOS $m, not 14.0"; exit 1; }; done
    if otool -L "$b"/MacOS/* "$b"/Frameworks/* | grep -E '^\s+(/opt/homebrew|/usr/local)'; then echo "needs Homebrew"; exit 1; fi
    python3 tools/share_check.py "$new/Screamer.app"; cp recomplauncher.json "$new/"; (cd $new; zip -qryX out.zip Screamer.app recomplauncher.json); mv $new/out.zip "$dest/Screamer-macos-arm64.zip"; ls -la "$dest/Screamer-macos-arm64.zip" ;;
win)
    if [[ ! -f $art/shared.ico || $art/icon.png -nt $art/shared.ico ]]; then for n in 16 32 48 64 128 256; do sips -z $n $n $art/icon.png --out $new/$n.png >/dev/null; done; python3 tools/ico.py $new $art/shared.ico; fi
    T=(open_launcher); make build/win -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=x86_64 -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres
    d="$new/Screamer for Windows"; mkdir -p "$d/program"; cp build/win/open_launcher.exe "$d/Screamer.exe"; cp build/win/open/{screamer1,screamer2,rally}.exe build/win/convert/convert.exe build/win/convert/convert.stamp win/sdl3/bin/SDL3.dll "$d/program/"; licences "$d/program/licences" win/sdl3/LICENSE.txt
    x86_64-w64-mingw32-strip "$d/Screamer.exe" "$d"/program/{screamer1,screamer2,rally}.exe; cp recomplauncher.json "$d/"; sed 's/$/\r/' win/README-shared.txt > "$d/README.txt"; touch "$d/program/.screamer-recomp"; xattr -cr "$d"
    if x86_64-w64-mingw32-objdump -p "$d/Screamer.exe" "$d"/program/*.exe | awk '/DLL Name/{print $3}' | sort -u | grep -iE 'libgcc|libstdc|winpthread'; then echo "still needs MinGW's own DLLs"; exit 1; fi
    python3 tools/share_check.py "$d"; (cd $new; zip -qrX out.zip "Screamer for Windows"); mv $new/out.zip "$dest/Screamer-windows-x64.zip"; ls -la "$dest/Screamer-windows-x64.zip" ;;
linux)
    T=(launcher); make build/linux -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_TOOLCHAIN_FILE=linux/toolchain.cmake; ll=/opt/homebrew/opt/llvm@18/bin; a=$new/AppDir; u=$a/usr/bin; mkdir -p $u; licences $a/usr/share/doc/screamer linux/sdl3/LICENSE.txt; cp linux/fonts/OFL.txt $a/usr/share/doc/screamer/Roboto-OFL.txt
    cp build/linux/launcher $u/screamer; cp build/linux/open/{screamer1,screamer2,rally} build/linux/convert/convert build/linux/convert/convert.stamp linux/fonts/*.ttf $art/header-*.jpg $u/; sips -s format png -z 256 256 $art/icon.png --out $u/icon.png >/dev/null; P=($u/{screamer,screamer1,screamer2,rally,convert}); $ll/llvm-strip $P
    if $ll/llvm-nm -D --defined-only $P 2>/dev/null | grep -E ' [TBDRVA] ' | grep -vE ' ((_init|_fini|_IO_stdin_used|main|scr_[a-z0-9_]+)$|.*@GLIBC)'; then echo "exported by mistake"; exit 1; fi
    bad=$($ll/llvm-nm -D --undefined-only $P | sed -n 's/.* \([^ ]*@GLIBC_2\.\([0-9]*\)\).*/\2 \1/p' | awk '$1 > 35 {print $2}' | sort -u); [[ -z $bad ]] || { echo "needs a newer Linux: $bad"; exit 1; }
    bad=$($ll/llvm-readelf -d $P | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' | sort -u | grep -vE '^(libc|libm|libmvec|ld-linux-x86-64)\.so' || true); [[ -z $bad ]] || { echo "needs more than the C library: $bad"; exit 1; }
    cp linux/screamer.desktop recomplauncher.json $a/; cp $u/icon.png $a/screamer.png; ln -s screamer.png $a/.DirIcon; ln -s usr/bin/screamer $a/AppRun; xattr -cr $a; chmod -R a+rX $a; python3 tools/share_check.py $a
    mksquashfs $a $new/fs -root-owned -noappend -no-xattrs -comp zstd -Xcompression-level 19 -quiet -no-progress >/dev/null; cat linux/runtime-x86_64 $new/fs > $new/out; chmod 755 $new/out; mv $new/out "$dest/Screamer-linux-x86_64.AppImage"; ls -la "$dest/Screamer-linux-x86_64.AppImage" ;;
*) echo "mac, win or linux"; exit 1 ;; esac
