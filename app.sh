#!/bin/zsh
# app.sh [DEST_DIR]: builds the games and the launcher and puts Screamer.app together (default: build/). The app holds code
# and data made from your own copies of the games: keep it to yourself.
set -e; cd "${0:A:h}"; dest=${1:-build}; app="$dest/Screamer.app"; games=${SCREAMER_GAMES:-${0:A:h:h:h:h}/RECOMP/_DISCS}
./build.sh > build/build.log 2>&1 || { tail -20 build/build.log; exit 1; }
mkdir -p build/launcher; xcrun swiftc -O -swift-version 5 -parse-as-library -target arm64-apple-macos14.0 launcher/*.swift -o build/launcher/Launcher
new=$(mktemp -d build/app.XXXXXX); b="$new/Screamer.app/Contents"; mkdir -p "$b/MacOS" "$b/Resources" "$b/Frameworks"
sed "s#@GAMES@#$games#" res/Info.plist > "$b/Info.plist"; cp build/launcher/Launcher "$b/MacOS/"
lib=$(otool -L build/screamer1 | awk '/libSDL3/{print $1}'); cp -L "$lib" "$b/Frameworks/libSDL3.0.dylib"; chmod u+w "$b/Frameworks/libSDL3.0.dylib"; install_name_tool -id @rpath/libSDL3.0.dylib "$b/Frameworks/libSDL3.0.dylib" 2>/dev/null
for g in screamer1 screamer2 rally; do [[ -x build/$g ]] || continue; cp build/$g "$b/MacOS/"; cp build/$g.bin "$b/Resources/"; install_name_tool -change "$lib" @executable_path/../Frameworks/libSDL3.0.dylib "$b/MacOS/$g" 2>/dev/null; strip -x "$b/MacOS/$g" 2>/dev/null; done
for f in art/header-*.jpg(N); do cp $f "$b/Resources/"; done
if [[ -f art/icon.png ]]; then s="$new/AppIcon.iconset"; mkdir "$s"; for n in 16 32 128 256 512; do sips -z $n $n art/icon.png --out "$s/icon_${n}x$n.png" >/dev/null; sips -z $((n*2)) $((n*2)) art/icon.png --out "$s/icon_${n}x$n@2x.png" >/dev/null; done; iconutil -c icns "$s" -o "$b/Resources/AppIcon.icns"; fi
xattr -cr "$new/Screamer.app"; for f in "$b"/Frameworks/*.dylib "$b"/MacOS/{screamer1,screamer2,rally}(N) "$b/MacOS/Launcher"; do codesign -f -s - "$f" 2>/dev/null; done; codesign -f -s - "$new/Screamer.app" 2>/dev/null
codesign --verify --deep --strict "$new/Screamer.app"
if otool -L "$b"/MacOS/* "$b"/Frameworks/* | grep -E '^\s+(/opt/homebrew|/usr/local)'; then echo "still needs Homebrew"; exit 1; fi
for f in "$b"/MacOS/* "$b"/Frameworks/*; do m=$(vtool -show-build "$f" | awk '/minos/{print $2}'); [[ $m = 14.0 ]] || { echo "${f:t} is for macOS $m, not 14.0"; exit 1; }; done
# only ever replaces a Screamer.app made by this script
if [[ -e "$app" ]]; then [[ $(defaults read "${app:A}/Contents/Info" CFBundleIdentifier 2>/dev/null) = local.recomp.screamer ]] || { echo "$app is something else: left alone"; exit 1; }; mv "$app" "$new/old.app"; fi
mkdir -p "$dest"; mv "$new/Screamer.app" "$app"; rm -r -- "${new:?}"; echo "$app"
