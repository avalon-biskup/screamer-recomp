#!/bin/zsh
# release.sh VERSION [DEST_DIR]: the three versions, each in one file named for its system, with recomplauncher.json inside (default: build/release).
# They hold code and data made from your own copies of the games: keep them to yourself.
set -e; cd "${0:A:h}"; v=${1:?usage: release.sh VERSION [DEST_DIR]}; dest=${2:-build/release}; n="Screamer-Recomp-v$v"; mkdir -p "$dest"; dest=${dest:A}
new=$(mktemp -d build/rel.XXXXXX); python3 tools/recomplauncher_check.py
./app.sh "$new/mac"; ./win.sh "$new/win"; ./linux.sh "$new/linux"
cp recomplauncher.json "$new/mac/"; (cd "$new/mac"; zip -qryX ../mac.zip Screamer.app recomplauncher.json)
mv "$new/mac.zip" "$dest/$n-macos-arm64.zip"; mv "$new/win/Screamer for Windows.zip" "$dest/$n-windows-x64.zip"; mv "$new/linux/Screamer-x86_64.AppImage" "$dest/$n-linux-x86_64.AppImage"
rm -r -- "${new:?}"; ls "$dest"/$n-*
