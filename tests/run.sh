#!/bin/zsh
# run.sh GAME SECONDS OUTDIR [script lines on stdin]: hidden, muted run; pictures are converted to png
cd "${0:A:h:h}"; g=$1 s=$2 o=$3; mkdir -p $o; dir=${SCREAMER_GAMES:-${0:A:h:h:h:h:h}/RECOMP/_DISCS}; [[ $g = screamer1 ]] && d="$dir/Screamer" || d="$dir/Screamer 2"; [[ $g = rally ]] && d="$dir/Screamer Rally"
{ echo "0 speed ${SPEED:-1}"; cat; echo "$((s*1000)) quit x" } | sed "s#shot \([^/]*\)\$#shot $o/\1.bmp#" | sort -n -s > $o/script
x=${RUN_FROM:-build}/$g; [[ -n $WINE_TEST ]] && { . tests/wine.sh; x="$CX/bin/wineloader build/win/$g.exe"; }   # the Windows version
[[ -n $LINUX_TEST ]] && { . tests/linux.sh; cp build/linux/$g{,.bin} $LT/bin/; x="lx -e SCR_CALM -e SCR_ALARM -e SCR_ENTRIES -e SCR_SMC -e SCR_LINES=${SCR_LINES:-480} -- $LT/bin/$g"; }     # the Linux version (OUTDIR inside LINUX_TEST)
export SDL_VIDEODRIVER=dummy SCR_CALM=${CALM-1} SCR_ALARM=$((s*3+40)) SCR_ENTRIES=$o/entries SCR_SMC=$o/smc; [[ -n $SCR_CALM ]] || unset SCR_CALM
${=x} --game "$d" --save $o/save-$g --mute --script $o/script ${=ARGS} > $o/log 2>&1; r=$?
for f in $o/*.bmp(N); do sips -s format png $f --out ${f:r}.png >/dev/null 2>&1; rm $f; done; echo "exit $r"
