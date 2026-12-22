#!/bin/zsh
# play.sh 1|2|rally [options]: starts a game without the launcher, e.g. ./play.sh 2 --aspect 21:9 --fps original
cd "${0:A:h}"; n=${1:?usage: play.sh 1|2|rally [options]}; shift; d=${SCREAMER_GAMES:-${0:A:h:h:h:h}/RECOMP/_DISCS}/Screamer; g=screamer$n; [[ $n = 2 ]] && d="$d 2"; [[ $n = rally ]] && d="$d Rally" g=rally
exec build/$g --game "$d" --save "save/$g" "$@"
