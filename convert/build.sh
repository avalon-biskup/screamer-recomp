#!/bin/zsh
# build.sh [mac|win|linux] [OUT_DIR]: the converter, from the libraries that setup.sh has built (default: mac, into build/convert or build/SYSTEM/convert)
set -e; cd "${0:A:h:h}"; sys=${1:-mac}; d=$PWD/build/deps; L=$d/$sys/llvm
case $sys in
mac) o=build/convert; cxx=(clang++ -arch arm64 -mmacosx-version-min=14.0); link=(-Wl,-dead_strip); st=(strip); exe=; lld=MachO ;;
win) o=build/win/convert; cxx=(x86_64-w64-mingw32-g++ -D_WIN32_WINNT=0x0A00 -include cstdint -Wno-misleading-indentation); link=(-static -Wl,--gc-sections,--stack,16777216 -lpsapi -lshell32 -lole32 -luuid -ladvapi32 -lversion -lws2_32 -lntdll); st=(x86_64-w64-mingw32-strip); exe=.exe; lld=COFF ;;
linux) o=build/linux/convert; l=/opt/homebrew/opt/llvm@18/bin; cxx=($l/clang++ --target=x86_64-linux-gnu --sysroot=$PWD/linux/sysroot -fPIE); link=(-pie -fuse-ld=lld -static-libstdc++ -static-libgcc -Wl,--gc-sections -lm); st=($l/llvm-strip); exe=; lld=ELF ;;
*) echo "mac, win or linux"; exit 1 ;; esac
o=${2:-$o}; mkdir -p $o; for f in $L/lib/liblld$lld.a $d/$sys/capstone/libcapstone.a; do [[ -f $f ]] || { echo "$f is missing: see convert/setup.sh"; exit 1; }; done
python3 convert/mkgames.py; echo "#define STAMP \"$(cat convert/*.cpp convert/*.h | shasum | cut -c1-12)\"" > $o/stamp.h; sed 's/.*"\(.*\)".*/\1/' $o/stamp.h > $o/convert.stamp
F=($cxx -std=c++17 -O2 -Wall -ffunction-sections -fdata-sections -Iconvert -I$o); I=(-I$d/src/llvm/include -I$L/include -I$d/src/clang/include -I$L/tools/clang/include -I$d/src/lld/include -w); p=()
$F -I$d/capstone/include -c convert/translate.cpp -o $o/translate.o & p+=$!; for f in games headers main; do $F -c convert/$f.cpp -o $o/$f.o & p+=$!; done
$F $I -fno-rtti -c convert/compile.cpp -o $o/compile.o & p+=$!; $F $I -c convert/import.cpp -o $o/import.o & p+=$!; for x in $p; do wait $x || exit 1; done
res=(); [[ $sys = win ]] && { printf '#include <windows.h>\n1 RT_MANIFEST "%s"\n' "$PWD/win/app.manifest" > $o/convert.rc; x86_64-w64-mingw32-windres $o/convert.rc $o/res.o; res=($o/res.o); }
libs=($L/lib/*.a $d/$sys/capstone/libcapstone.a); [[ $sys = mac ]] || libs=(-Wl,--start-group $libs -Wl,--end-group)
$cxx $o/{translate,games,headers,main,compile,import}.o $res $libs $link -o $o/convert$exe; $st $o/convert$exe
# LLVM's messages name its source files: not with this computer's folders
python3 - $o/convert$exe "$d/src/" <<'P'
import sys; p, a = sys.argv[1], sys.argv[2].encode(); d = open(p, 'rb').read(); open(p, 'r+b').write(d.replace(a, b'/src' + b'/' * (len(a) - 4)))
P
[[ $sys = mac ]] && codesign -f -s - $o/convert 2>/dev/null; ls -la $o/convert$exe
