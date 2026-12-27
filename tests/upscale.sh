#!/bin/zsh
# upscale.sh PICTURE OUTDIR: one picture and one texture through the upscaling of all three renderers, unseen; says how far Windows and Linux are from the Mac.
# Needs WINE_TEST and LINUX_TEST (wine.sh, linux.sh), ImageMagick and what builds the three versions. OUTDIR inside LINUX_TEST.
cd "${0:A:h:h}"; o=$2; mkdir -p $o; magick $1 -alpha off -depth 8 BGRA:$o/in.raw; python3 - $o $(magick identify -format '%w %h' $1) <<'P'
import sys,struct
o,w,h=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]); d=open(o+'/in.raw','rb').read(); open(o+'/in.bmp','wb').write(b'BM'+struct.pack('<IHHIIiiHHIIiiII',54+len(d),0,0,54,40,w,-h,1,32,0,len(d),0,0,0,0)+d)
P
clang -O2 -fobjc-arc -Iruntime tests/upscale_test.c runtime/gpu.m -framework Metal -framework QuartzCore -framework Foundation -o $o/mac && $o/mac $o/in.bmp $o/mac || exit 1
x86_64-w64-mingw32-gcc -O2 -Iruntime -c tests/upscale_test.c -o $o/win.o && x86_64-w64-mingw32-g++ -O2 -std=c++20 -Iruntime $o/win.o runtime/gpu_d3d.cpp -ld3d11 -ldxgi -ldxguid -static -o $o/win.exe || exit 1; ( . tests/wine.sh; wine $o/win.exe Z:$o/in.bmp Z:$o/win ) 2>$o/win.log || { tail $o/win.log; exit 1; }
/opt/homebrew/opt/llvm@18/bin/clang --target=x86_64-linux-gnu --sysroot=$PWD/linux/sysroot -fuse-ld=lld -O2 -w -D_GNU_SOURCE -Iruntime -Ilinux/sdl3/include tests/upscale_test.c runtime/gpu_gl.c linux/sdl3/lib/libSDL3.a -static-libgcc -Wl,--gc-sections,--as-needed -lm -o $o/lin || exit 1; . tests/linux.sh; lx $o/lin $o/in.bmp $o/lin 2>$o/lin.log || { tail $o/lin.log; exit 1; }
python3 - $o <<'P'
import sys
o=sys.argv[1]; bad=0
for k in 'picture','texture':
    # (a few pixels do: where two ways are as good as each other, rounding decides)
    a=open(f'{o}/mac-{k}.bmp','rb').read()[54:]
    for s in 'win','lin':
        b=open(f'{o}/{s}-{k}.bmp','rb').read()[54:]; assert len(a)==len(b); d=[max(abs(a[i+j]-b[i+j]) for j in range(3)) for i in range(0,len(a),4)]; n=sum(x>2 for x in d); print(f'{k} {s}: {100*n/len(d):.3f} % of the pixels differ by more than 2, most {max(d)}'); bad|=n>len(d)/200
print('upscale: PROBLEMS' if bad else 'upscale: ok'); sys.exit(bad)
P
