#!/bin/zsh
# linux_test.sh NAME: the finished AppImage in Ubuntu 26.04 (see linux.sh) on an X11 desktop nobody sees: started mounted and unpacked, from a folder with spaces and accents, with game folders
# with lower-case names beside it (copied to a disk that tells the cases apart); the window, resizing, full screen, coming back. ONLY=rally: that game alone. Pictures and logs go to $LINUX_TEST/NAME/o (a new NAME each time)
cd "${0:A:h:h}"; . tests/linux.sh; O="$LT/${1:?a new name}/Été à deux"; [[ -e $O ]] && { echo "$O exists already"; exit 1; }; mkdir -p $O/{desk,o}
cp ${APPIMAGE_FILE:-build/Screamer-x86_64.AppImage} $O/desk/Screamer-x86_64.AppImage || exit 1
printf '\0\0\0' | dd of=$O/desk/Screamer-x86_64.AppImage bs=1 seek=8 conv=notrunc 2>/dev/null     # Rosetta doesn't take a program with the AppImage mark in its header; Linux itself ignores the mark
python3 - $LG $O/desk <<'P'
import os,sys
for g in 'Screamer','Screamer 2','Screamer Rally':
    s=sys.argv[1]+'/'+g
    for r,_,fs in os.walk(s):
        q=os.path.join(sys.argv[2],g.lower(),os.path.relpath(r,s).lower()); os.makedirs(q,exist_ok=True)
        for f in fs: os.symlink(r+'/'+f,q+'/'+f.lower())
P
cp tests/linux_desktop.sh $O/desktop.sh; printf '0 speed 2\n56000 quit x\n' > $O/script; bad=0; ps=()
K=("mount 302 rally" "extract 184 screamer2" "mount 66 screamer1"); for k in $K; do [[ -z $ONLY || $k = *$ONLY ]] || continue; ( lx --device /dev/fuse --cap-add SYS_ADMIN --security-opt apparmor=unconfined -e SCR_LINES=480 -- timeout 100 bash $O/desktop.sh $O ${=k} > $O/o/${k##* }.txt 2>&1 ) & ps+=($!); done
for p in $ps; do wait $p || bad=1; done; cat $O/o/*.txt; (( bad )) && { echo "linux_test: PROBLEMS"; exit 1; }; echo "linux_test: ok"
