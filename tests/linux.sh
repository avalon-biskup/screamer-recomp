# source: runs the Linux programs in Ubuntu 26.04 or 22.04 (Docker), where there is neither a screen nor sound: SDL draws offscreen with Mesa's software driver.
# LINUX_TEST: a folder that the Docker machine can see (for programs and results), as it must see the folder with the games; LINUX_OPTS: more docker options; LINUX_IMAGE: an Ubuntu with
# libegl1 libgl1 libgl1-mesa-dri fuse3 xvfb. On this Mac: colima start --profile screamer --activate=false --vm-type vz --vz-rosetta --mount $LINUX_TEST:w --mount GAMES
D=(docker --context ${LINUX_DOCKER:-colima-screamer}); LT=${LINUX_TEST:?set LINUX_TEST to a folder for the test area}; LG=${SCREAMER_GAMES:-${PWD:h:h:h}/RECOMP/_DISCS}; mkdir -p $LT/bin
# lx [docker options --] command...: its output is what the command prints
lx(){ local o=(); if [[ ${@[(I)--]} -gt 0 ]]; then o=("${@[1,${@[(i)--]}-1]}"); shift ${@[(i)--]}; fi; "${D[@]}" run --rm --network none --platform linux/amd64 -v $LT:$LT -v "${LG}:${LG}:ro" -e SDL_VIDEODRIVER=offscreen -e SDL_AUDIODRIVER=dummy -e XDG_RUNTIME_DIR=/tmp ${=LINUX_OPTS} $o ${LINUX_IMAGE:-screamer-test} "$@"; }
