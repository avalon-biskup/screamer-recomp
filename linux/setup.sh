#!/bin/zsh
# setup.sh SDL3-3.4.x.tar.gz [DOCKER_CONTEXT]: puts what linux.sh builds with into linux/ (once; about 80 MB, not in git): the C and C++ headers and start-up files
# of Ubuntu 22.04 (sysroot/) and SDL3 as a static library made there (sdl3/). Needs Docker able to run linux/amd64
# (on this Mac: colima start --profile screamer --vm-type vz --vz-rosetta --activate=false, then the context colima-screamer).
# linux/runtime-x86_64 is the start-up code of AppImages, from the releases of https://github.com/AppImage/type2-runtime.
set -e; cd "${0:A:h}"; tar=${1:?SDL3 source}; d=(docker --context ${2:-colima-screamer})
"${d[@]}" build -q --platform linux/amd64 -t screamer-build22 - < Dockerfile >/dev/null
"${d[@]}" run --rm -i --network none --platform linux/amd64 screamer-build22 bash -c 'set -e; exec 3>&1 1>&2; cat > /s.tgz; mkdir -p /s /o/usr/lib/x86_64-linux-gnu; cd /s; cmake -E tar xf /s.tgz
  cmake -S SDL3* -B b -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/o/sdl3 -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF -DSDL_CAMERA=OFF -DSDL_X11_XTEST=OFF -DCMAKE_C_FLAGS="-ffunction-sections -fdata-sections"; ninja -C b install | tail -1; cp SDL3*/LICENSE.txt /o/sdl3/
  cp -r /usr/include /usr/lib64 /o/usr/; mkdir -p /o/usr/lib/gcc; cp -r /usr/lib/gcc/x86_64-linux-gnu /o/usr/lib/gcc/; L=/usr/lib/x86_64-linux-gnu; cp -P $L/*crt*.o $L/libc.so* $L/libc_nonshared.a $L/libm.so* $L/libmvec* $L/libgcc_s* $L/ld-linux* /o$L/; cd /o; cmake -E tar cf /o.tar usr sdl3; cat /o.tar >&3' < $tar > new.tar
mkdir -p sysroot sdl3; tar xf new.tar -C sysroot usr; tar xf new.tar sdl3; rm new.tar; ln -sfn usr/lib sysroot/lib; ln -sfn usr/lib64 sysroot/lib64
ln -sfn ../lib/x86_64-linux-gnu/ld-linux-x86-64.so.2 sysroot/usr/lib64/; echo ok   # (an absolute link in Ubuntu)
