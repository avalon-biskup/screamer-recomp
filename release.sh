#!/bin/zsh
# release.sh VERSION [DEST_DIR]: the three files for sharing, each named for its system, with recomplauncher.json inside (default: build/release).
# They hold nothing from the games (share.sh). Then: tests/share_test.sh for each.
set -e; cd "${0:A:h}"; v=${1:?usage: release.sh VERSION [DEST_DIR]}; dest=${2:-build/release}; n="Screamer-Recomp-v$v"; mkdir -p "$dest"; dest=${dest:A}
new=$(mktemp -d build/rel.XXXXXX); for s in mac win linux; do ./share.sh $s "$new"; done
mv "$new/Screamer-macos-arm64.zip" "$dest/$n-macos-arm64.zip"; mv "$new/Screamer-windows-x64.zip" "$dest/$n-windows-x64.zip"; mv "$new/Screamer-linux-x86_64.AppImage" "$dest/$n-linux-x86_64.AppImage"
rm -r -- "${new:?}"; ls -la "$dest"/$n-*
