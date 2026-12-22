# source: nav START_MS "KEYS" STEP_MS -> script lines that tap the keys one after the other
nav(){ local t=$1 k; for k in ${=2}; do printf '%d down %s\n%d up %s\n' $t $k $((t+90)) $k; t=$((t+$3)); done; }
R="Return Return Return Return Return Return Return Return"
S(){ local t; for t in ${=1}; do echo "$t shot p$t"; done; }
# race: script that is in a race, accelerating, from 26 s on (with SPEED=3: 9 real seconds)
race(){ nav 4000 "$R Return Return Return Return" 1700; echo "25000 down Up"; }
# perf: like race, back at normal speed from 27 s on, frame statistics from 29 s to END_S
perf(){ race; echo "27000 speed 1"; echo "29000 stats"; echo "$(($1*1000-500)) stats"; }
tapk(){ echo "$1 down $2"; echo "$(($1+120)) up $2"; }
# the same for Screamer Rally: in a race from 24 s on
rrace(){ nav 6000 "$R" 2400; echo "26000 down Up"; }
