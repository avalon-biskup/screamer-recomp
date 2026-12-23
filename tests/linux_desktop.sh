#!/bin/bash
# in the test machine: OUT(with desk/ holding the AppImage and game folders) mount|extract BUTTON_X NAME: a person's session on an X11 desktop that nobody sees
O=$1 how=$2 bx=$3 n=$4; T="/tmp/Été à deux"; cp -a "$O/desk" "$T"; cd "$T"; export HOME=$O/home-$n XDG_RUNTIME_DIR=/tmp DISPLAY=:7; mkdir -p "$HOME"; unset SDL_VIDEODRIVER SDL_AUDIODRIVER; bad=0; G=$HOME/.local/share/Screamer
no(){ echo "$n: PROBLEM: $*"; bad=1; }; pic(){ import -window root "$O/o/$n-$1.png"; };
Xvfb :7 -screen 0 1600x1000x24 +extension GLX >/dev/null 2>&1 & for i in $(seq 40); do xdpyinfo >/dev/null 2>&1 && break; sleep .1; done; openbox >/dev/null 2>&1 & sleep 1
[ $how = extract ] && export APPIMAGE_EXTRACT_AND_RUN=1; export SCREAMER_ARGS="--mute|--script|$O/script"; ./Screamer-x86_64.AppImage > "$O/o/$n.out" 2>&1 & P=$!
for i in $(seq 60); do W=$(xdotool search --onlyvisible --name '^Screamer$' 2>/dev/null | head -1); [ -n "$W" ] && break; sleep .3; done; [ -n "$W" ] || { no "no launcher window"; cat "$O/o/$n.out"; exit 1; }
sleep 1; xdotool mousemove --window $W $bx 449 click 1; sleep 1; pic 1; xdotool mousemove --window $W 664 661 click 1; echo "$n: launcher up ($how)"
for i in $(seq 40); do grep -q '^gl:' "$G/game.log" 2>/dev/null && break; sleep .5; done; sleep 5; pic 2; g=$(xdotool getactivewindow); [ -n "$g" ] && [ "$g" != "$W" ] || no "no game window"
xdotool windowsize $g 1000 700; sleep 2; pic 3; xdotool getwindowgeometry $g | tail -1; xdotool key --clearmodifiers alt+Return; sleep 3; pic 4; xdotool getwindowgeometry $g | tail -1; xdotool key alt+Return; sleep 2; pic 5; xdotool getwindowgeometry $g | tail -1
for i in $(seq 60); do pgrep -x "$n" >/dev/null || break; sleep .5; done; pgrep -x "$n" >/dev/null && no "the game did not end"      # (Screamer's own window has the launcher's title)
for i in $(seq 30); do xdotool search --onlyvisible --name '^Screamer$' >/dev/null 2>&1 && break; sleep .5; done; sleep 1; pic 6; W=$(xdotool search --onlyvisible --name '^Screamer$' 2>/dev/null | head -1); [ -n "$W" ] || no "the launcher did not come back"
[ -n "$W" ] && { xdotool windowactivate --sync $W; xdotool key alt+F4; for i in $(seq 40); do kill -0 $P 2>/dev/null || break; sleep .25; done; echo "$n: closed after $i quarter seconds"; pic 7; }; kill -0 $P 2>/dev/null && no "still running after it was closed"
L(){ grep -vE "DRI3|divide error"; }; grep -E 'gl:|error|CRASH|no CD' "$G/game.log" | L; L < "$G/game.log" | grep -qE 'error|CRASH|no CD' && bad=1; cat "$O/o/$n.out"; ls "$G" | tr '\n' ' '; echo; [ $bad = 0 ] && echo "$n: ok"; exit $bad
