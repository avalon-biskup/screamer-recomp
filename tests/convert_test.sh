#!/bin/zsh
# convert_test.sh OUTDIR: the shared version's converter (convert/): the same C as tools/recomp.py, and every kind of copy a player may bring
cd "${0:A:h:h}"; o=$1; mkdir -p $o; o=${o:A}; dir=${SCREAMER_GAMES:-${0:A:h:h:h:h:h}/RECOMP/_DISCS}; C=${CONVERT:-build/convert/convert}; bad=0
ok(){ echo "ok   $1"; }; no(){ echo "BAD  $1"; bad=1; }
R="$dir/Screamer Rally"
# 1. the translator
cat > $o/dump.cpp <<'X'
#include "translate.h"
#include <fstream>
#include <iterator>
int main(int,char**a){ std::ifstream f(a[1],std::ios::binary); std::string d((std::istreambuf_iterator<char>(f)),{}); Game g; if(!game_info(a[2],g))return 2; for(auto&x:translate(d,g)){ std::ofstream o(std::string(a[3])+"/"+x.first,std::ios::binary); o<<x.second; } }
X
P=build/deps; clang++ -std=c++17 -O1 -Iconvert -I$P/capstone/include $o/dump.cpp convert/translate.cpp convert/games.cpp $P/mac/capstone/libcapstone.a -o $o/dump || exit 1
for x in "screamer1:Screamer/STARTH.EXE" "screamer2:Screamer 2/S2_3DFX.EXE" "rally:Screamer Rally/STRT3FX.EXE"; do g=${x%%:*}; mkdir -p $o/c/$g; $o/dump "$dir/${x#*:}" $g $o/c/$g && diff -rq $o/c/$g gen/$g >/dev/null && ok "$g: same C as tools/recomp.py" || no "$g: C differs"; done
# 2. copies, all made from the games here
python3 tools/iso.py "$R/CD.bin" $o/cd >/dev/null
python3 -I - "$R/CD.bin" $o <<'X'
import sys,os
src,o=sys.argv[1:]; f=open(src,'rb'); data=82097+150   # track 2 starts at 18:14:47 of the file
data=(18*60+14)*75+47; os.makedirs(o+'/split',exist_ok=True); os.makedirs(o+'/iso',exist_ok=True)
with open(o+'/iso/rally.iso','wb') as w:            # plain sectors, no music
    for n in range(data): w.write(f.read(2352)[16:2064])
f.seek(0); a=open(o+'/split/Rally (Track 1).bin','wb'); b=open(o+'/split/Rally (Track 2).bin','wb')     # one file per track, as Redump has them
n=data*2352
while n: d=f.read(min(n,1<<20)); a.write(d); n-=len(d)
end=(22*60+42)*75+41; n=(end-data)*2352
b.write(b'\0'*2352*150)
while n: d=f.read(min(n,1<<20)); b.write(d); n-=len(d)
open(o+'/split/Rally.cue','w',newline='').write('FILE "Rally (Track 1).bin" BINARY\r\n  TRACK 01 MODE1/2352\r\n    INDEX 01 00:00:00\r\nFILE "Rally (Track 2).bin" BINARY\r\n  TRACK 02 AUDIO\r\n    INDEX 00 00:00:00\r\n    INDEX 01 00:02:00\r\n')
X
app="$o/Mac/Screamer.app/Contents/Resources/game"; mkdir -p "$app"; cp -R "$dir/Screamer/"{GFX,DATA,TABS,CONFIG,STARTH.EXE} "$app/"      # a guess at a Mac app: the files somewhere inside
mkdir -p $o/lower/sub; cp -R "$dir/Screamer 2/"{GFX,DATA,S2_3DFX.EXE} $o/lower/sub/; mv $o/lower/sub/S2_3DFX.EXE $o/lower/sub/x; mv $o/lower/sub/x $o/lower/sub/s2_3dfx.exe
(cd "$dir"; zip -qr1 $o/rally-folder.zip "Screamer Rally"; zip -qr1 $o/rally-nocd.zip "Screamer Rally" -x '*CD.bin' '*CD.cue'); (cd $o/iso; zip -q ../rally-iso.zip rally.iso); (cd $o/split; zip -q0 ../rally-split.zip *)
mkdir -p $o/wrong/START1 $o/evil; cp $o/cd/START1/STRT3FX.EXE $o/wrong/; echo hello > $o/evil/a.iso; echo hello > $o/evil/a.zip; touch $o/evil/setup_screamer.exe $o/evil/screamer.pkg; head -c 30000000 $o/rally-folder.zip > $o/evil/cut.zip
python3 -I - "$dir/Screamer/STARTH.EXE" $o/evil/up.zip <<'X'
import sys,zipfile
z=zipfile.ZipFile(sys.argv[2],'w'); z.write(sys.argv[1],'g/STARTH.EXE'); z.writestr('g/GFX/A','x'); z.writestr('g/DATA/A','x'); z.writestr('g/../../../escaped.txt','x')
X
# run NAME GAME SOURCE [expected error]; the first run of a game compiles it, the others find it made
run(){ local n=$1 g=$2 s=$3 want=$4 d=$o/out-$1 r f; mkdir -p $d; [[ -n $want ]] || for f in code bin made; do [[ -f $o/made/$g.$f ]] && cp $o/made/$g.$f $d/; done
    $C $g "$s" $d > $d/log 2> $d/err; r=$?
    if [[ -n $want ]]; then [[ $r = 1 ]] && grep -q "$want" $d/err && ok "$n: $(cat $d/err)" || no "$n: $r $(tail -1 $d/log) $(cat $d/err)"; [[ -z $(ls $d | grep -vE '^(log|err)$') ]] || no "$n left something behind: $(ls $d)"; return; fi
    [[ $r = 0 ]] && f=$(sed -n 's/^folder //p' $d/log) && [[ -d $f/GFX && -f $d/$g.code && -z $(ls $d | grep -E 'work-|\.new|\.cd$') ]] && ok "$n: ${f/$o/OUT}" || no "$n: $r $(cat $d/err)"
    mkdir -p $o/made; cp $d/$g.(code|bin|made) $o/made/ 2>/dev/null; }
run gog1 screamer1 "$dir/Screamer"; run gog2 screamer2 "$dir/Screamer 2"; run installed rally "$R"
run macapp screamer1 $o/Mac/Screamer.app & run macfolder screamer1 $o/Mac & run lowercase screamer2 $o/lower & run exefile screamer2 "$dir/Screamer 2/S2_3DFX.EXE" & run cue rally "$R/CD.cue" & run iso rally $o/iso/rally.iso & run split rally $o/split/Rally.cue & run zipped rally $o/rally-folder.zip & run zipped-iso rally $o/rally-iso.zip & run zipped-split rally $o/rally-split.zip & wait
run no-iso rally $o/evil/a.iso "not a CD image"; run no-zip rally $o/evil/a.zip "not a zip"; run cut-zip rally $o/evil/cut.zip "zip"; run installer screamer1 $o/evil/setup_screamer.exe "installer"; run pkg screamer1 $o/evil/screamer.pkg "installer"
run copied-cd rally $o/cd "not its CD"; run nocd-zip rally $o/rally-nocd.zip "not its CD"
run other-version rally $o/wrong "or another version"; run wrong-game screamer1 "$R" "no Screamer"; run gone rally $o/nothing "isn"; run escape screamer1 $o/evil/up.zip "odd file name"; [[ -e $o/escaped.txt || -e ${o:h}/escaped.txt ]] && no "a zip wrote outside its folder"
exit $bad
