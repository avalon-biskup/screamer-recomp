#!/bin/zsh
# setup.sh LLVM_SOURCE.tar.xz CAPSTONE_SOURCE.tar.gz [mac|win|linux]: builds the libraries that the converter consists of into build/deps/SYSTEM (once each; long).
# LLVM 18.1.8 (https://github.com/llvm/llvm-project/releases) and Capstone 5.0.x (https://github.com/capstone-engine/capstone). The code generators run on this Mac
# come from Homebrew's llvm@18, which must be the same version. win: Homebrew's mingw-w64; linux: linux/setup.sh first.
set -e; llvm=${1:A} cap=${2:A} sys=${3:-mac}; cd "${0:A:h:h}"; d=$PWD/build/deps; mkdir -p $d/$sys; J=${JOBS:-10}; LL=/opt/homebrew/opt/llvm@18/bin
[[ -d $d/src/llvm ]] || { mkdir -p $d/src; tar xf $llvm -C $d/src --strip-components 1 --exclude '*/test' 'llvm-project-*/llvm' 'llvm-project-*/clang' 'llvm-project-*/lld' 'llvm-project-*/cmake' 'llvm-project-*/third-party' 'llvm-project-*/libunwind/include'; }
[[ -d $d/capstone ]] || { mkdir -p $d/capstone; tar xf $cap -C $d/capstone --strip-components 1; }
c=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF)
case $sys in
mac) t=AArch64 trip=arm64-apple-macosx14.0; c+=(-DCMAKE_OSX_DEPLOYMENT_TARGET=14.0 -DCMAKE_OSX_ARCHITECTURES=arm64) ;;
win) t=X86 trip=x86_64-w64-windows-gnu; c+=(-DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=x86_64 -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres "-DCMAKE_CXX_FLAGS=-include cstdint -w" -DCMAKE_C_FLAGS=-w) ;;
linux) t=X86 trip=x86_64-unknown-linux-gnu; c+=(-DCMAKE_TOOLCHAIN_FILE=$PWD/linux/toolchain.cmake -DCMAKE_ASM_COMPILER_TARGET=x86_64-linux-gnu "-DCMAKE_CXX_FLAGS=-ffunction-sections -fdata-sections") ;;
esac
cmake $c -S $d/src/llvm -B $d/$sys/llvm -DLLVM_ENABLE_PROJECTS="clang;lld" -DLLVM_TARGETS_TO_BUILD=$t -DLLVM_HOST_TRIPLE=$trip -DLLVM_DEFAULT_TARGET_TRIPLE=$trip -DLLVM_NATIVE_TOOL_DIR=$LL -DLLVM_TABLEGEN=$LL/llvm-tblgen -DCLANG_TABLEGEN=$LL/clang-tblgen \
  -DLLVM_ENABLE_ZLIB=OFF -DLLVM_ENABLE_ZSTD=OFF -DLLVM_ENABLE_LIBXML2=OFF -DLLVM_ENABLE_TERMINFO=OFF -DLLVM_ENABLE_LIBEDIT=OFF -DLLVM_ENABLE_LIBPFM=OFF -DLLVM_ENABLE_PLUGINS=OFF -DLLVM_ENABLE_UNWIND_TABLES=OFF -DLLVM_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_BENCHMARKS=OFF -DLLVM_INCLUDE_EXAMPLES=OFF \
  -DLLVM_BUILD_TOOLS=OFF -DLLVM_ENABLE_ASSERTIONS=OFF -DCLANG_ENABLE_STATIC_ANALYZER=OFF -DCLANG_ENABLE_ARCMT=OFF -DCLANG_ENABLE_OBJC_REWRITER=OFF -DLLVM_APPEND_VC_REV=OFF -DLLVM_ENABLE_BINDINGS=OFF > $d/$sys/llvm.cfg 2>&1 || { tail -20 $d/$sys/llvm.cfg; exit 1; }
case $sys in mac) L=lldMachO;; win) L=lldCOFF;; linux) L=lldELF;; esac
nice ninja -C $d/$sys/llvm -j$J clangFrontend clangCodeGen $L lldCommon LLVM${t}CodeGen LLVM${t}AsmParser > $d/$sys/llvm.log 2>&1 || { grep -m5 -A8 -E 'error|FAILED' $d/$sys/llvm.log; exit 1; }
cmake $c -S $d/capstone -B $d/$sys/capstone -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCAPSTONE_ARCHITECTURE_DEFAULT=OFF -DCAPSTONE_X86_SUPPORT=ON -DCAPSTONE_BUILD_CSTOOL=OFF -DCAPSTONE_BUILD_TESTS=OFF -DCAPSTONE_BUILD_CSTEST=OFF > $d/$sys/capstone.cfg 2>&1; nice ninja -C $d/$sys/capstone -j$J > $d/$sys/capstone.log 2>&1 || { tail -20 $d/$sys/capstone.log; exit 1; }
echo "$sys ok"
