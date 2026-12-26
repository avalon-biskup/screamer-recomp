#!/bin/zsh
# setup.sh SDL3-3.4.x.tar.gz: builds SDL3 for macOS 14 and later into mac/sdl3 (once; not in git). Homebrew's SDL3 only runs on the macOS
# it was made for. The source is at https://github.com/libsdl-org/SDL/releases.
set -e; tar=${1:?SDL3 source}; tar=${tar:A}; cd "${0:A:h}"; w=$(mktemp -d); tar xf "$tar" -C $w; s=($w/SDL3-*); o="$PWD/sdl3"
cmake -S $s -B $w/b -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0 -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_INSTALL_PREFIX="$o" -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST_LIBRARY=OFF -DSDL_CAMERA=OFF > $w/log
cmake --build $w/b -j >> $w/log 2>&1 || { tail -30 $w/log; exit 1; }
cmake --install $w/b >> $w/log; cp $s/LICENSE.txt "$o/"
install_name_tool -id "$o/lib/libSDL3.0.dylib" "$o/lib/libSDL3.0.dylib" 2>/dev/null; codesign -f -s - "$o/lib/libSDL3.0.dylib" 2>/dev/null; vtool -show-build "$o/lib/libSDL3.0.dylib" | grep minos
