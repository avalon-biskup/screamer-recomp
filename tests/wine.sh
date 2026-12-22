# source: runs Windows programs in CrossOver's Wine with a test area of its own (WINEPREFIX), without windows on the Mac's screen and
# without sound: both are switched off in that area (Wine drops SDL_VIDEODRIVER and SDL_AUDIODRIVER, so those alone do nothing)
CX=${CROSSOVER:-/Applications/CrossOver.app}/Contents/SharedSupport/CrossOver
export WINEPREFIX=${WINE_TEST:?set WINE_TEST to a folder for the test area} WINEDEBUG=${WINEDEBUG:--all} WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d" CX_ROOT=$CX
[[ -f $WINEPREFIX/quiet ]] || { mkdir -p $WINEPREFIX; for i in Graphics:null Audio:; do $CX/bin/wineloader reg add 'HKCU\Software\Wine\Drivers' /v ${i%%:*} /d "${i#*:}" /f >/dev/null 2>&1 || { echo "no quiet test area"; exit 1; }; done; touch $WINEPREFIX/quiet; }
export SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy
wine(){ $CX/bin/wineloader "$@"; }
