#!/bin/zsh
# perf.sh OUTDIR [ARGS]: a race in each game at normal speed (hidden, muted): frames, drawing time, processor time in % of one core
cd "${0:A:h:h}"; o=$1; shift; . tests/nav.sh; b=${BUILD:-build}
m(){ echo "$1 speed 1"; echo "$(($1+1000)) stats"; echo "$(($1+13000)) stats"; }
one(){ local g=$1 d=$o/$1 s=$2 p i t; mkdir -p $d; cat > $d/in; CALM= SPEED=3 ARGS="--aspect 16:9" tests/run.sh $g $s $d < $d/in >/dev/null &
    for i in {1..300}; do grep -q '^frames' $d/log 2>/dev/null && break; sleep .2; done; p=$(pgrep -f "/$g --game.*$d/save" | head -1); t=$(ps -o cputime= -p $p); sample $p 6 1 -file $d/sample.txt >/dev/null 2>&1; t="$t $(ps -o cputime= -p $p)"; wait
    echo "$g: $(echo $t | awk '{split($1,a,":");split($2,b,":");print a[1]*60+a[2], b[1]*60+b[2]}' | awk '{printf "%.0f%% of a core (with the profiler)",($2-$1)/6.4*100}') | $(grep '^frames' $d/log | tail -1)"; }
{ race; m 36000; } | one screamer1 50 & { race; m 27000; } | one screamer2 41 & { rrace; m 29000; } | one rally 43 & wait
