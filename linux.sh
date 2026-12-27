#!/bin/zsh
# linux.sh [build | DEST_DIR]: makes the Linux version on this Mac: Homebrew's llvm@18 and squashfs, and what linux/setup.sh has put into linux/.
# "build" only compiles; otherwise Screamer-x86_64.AppImage goes to DEST_DIR (default: build/).
set -e; cd "${0:A:h}"; b=build/linux; mkdir -p $b; ll=/opt/homebrew/opt/llvm@18/bin
for f in linux/sysroot/usr/include/stdio.h linux/sdl3/lib/libSDL3.a linux/runtime-x86_64 $ll/ld.lld; do [[ -e $f ]] || { echo "$f is missing: see linux/setup.sh"; exit 1; }; done
echo "617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46  linux/runtime-x86_64" | shasum -a 256 -c - >/dev/null || { echo "linux/runtime-x86_64 is not the expected one"; exit 1; }
cmake -S . -B $b -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_TOOLCHAIN_FILE=linux/toolchain.cmake > $b/build.log 2>&1 && cmake --build $b -j10 >> $b/build.log 2>&1 || { grep -E 'error|undefined' $b/build.log | head -20; tail -3 $b/build.log; exit 1; }
# a function of ours with the name of a system function would take its place in SDL and in the graphics driver
if $ll/llvm-nm -D --defined-only $b/{screamer1,screamer2,rally,launcher} | grep -E ' [TBDR] ' | grep -vE ' ((_init|_fini|_IO_stdin_used|main)$|.*@GLIBC)'; then echo "exported by mistake"; exit 1; fi
# nothing newer than Ubuntu 22.04's C library (2.35), or older systems could not start it
new=$($ll/llvm-nm -D --undefined-only $b/{screamer1,screamer2,rally,launcher} | sed -n 's/.* \([^ ]*@GLIBC_2\.\([0-9]*\)\).*/\2 \1/p' | awk '$1 > 35 {print $2}' | sort -u); [[ -z $new ]] || { echo "needs a newer Linux: $new"; exit 1; }
cp linux/fonts/*.ttf art/header-*.jpg $b/; sips -s format png -z 256 256 art/icon.png --out $b/icon.png >/dev/null
[[ ${1:-} = build ]] && exit 0
dest=${1:-build}; new=$(mktemp -d build/lnx.XXXXXX); a=$new/AppDir; u=$a/usr/bin; mkdir -p $u $a/usr/share/doc/screamer
cp $b/launcher $u/screamer; cp $b/{screamer1,screamer2,rally}{,.bin} $b/*.ttf $b/header-*.jpg $b/icon.png $u/; $ll/llvm-strip $u/{screamer,screamer1,screamer2,rally}; cp linux/sdl3/LICENSE.txt $a/usr/share/doc/screamer/SDL3-LICENSE.txt; cp linux/fonts/OFL.txt $a/usr/share/doc/screamer/Roboto-OFL.txt
cp linux/screamer.desktop recomplauncher.json $a/; cp $b/icon.png $a/screamer.png; ln -s screamer.png $a/.DirIcon; ln -s usr/bin/screamer $a/AppRun; xattr -cr $a; chmod -R a+rX $a
bad=$($ll/llvm-readelf -d $u/{screamer,screamer1,screamer2,rally} | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' | sort -u | grep -vE '^(libc|libm|libmvec|ld-linux-x86-64)\.so' || true); [[ -z $bad ]] || { echo "needs more than the C library: $bad"; exit 1; }
mksquashfs $a $new/fs -root-owned -noappend -no-xattrs -comp zstd -Xcompression-level 19 -quiet -no-progress >/dev/null; cat linux/runtime-x86_64 $new/fs > $new/out; chmod 755 $new/out
mkdir -p "$dest"; out="$dest/Screamer-x86_64.AppImage"; mv $new/out "$out"; rm -r -- "${new:?}"; echo "$out"
