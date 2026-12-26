#!/bin/zsh
# The games' own executables -> generated C -> native programs. Needs: python3 + capstone, cmake, SDL3 (mac/setup.sh, once).
set -e
cd "${0:A:h}"; G=${SCREAMER_GAMES:-${0:A:h:h:h:h}/RECOMP/_DISCS}
gen(){ [[ -f $1 ]] || return 0; if [[ ! gen/$2/image.bin -nt tools/recomp.py || -n $(find tools/games -name "$2*" -newer gen/$2/image.bin 2>/dev/null) ]]; then mkdir -p gen/$2; python3 tools/recomp.py "$1" $2 gen/$2; fi }
gen "$G/Screamer/STARTH.EXE" screamer1 & gen "$G/Screamer 2/S2_3DFX.EXE" screamer2 & gen "$G/Screamer Rally/STRT3FX.EXE" rally & wait
cmake -S . -B build >/dev/null
cmake --build build -j
