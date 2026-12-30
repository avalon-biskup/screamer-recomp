#!/usr/bin/env python3
"""share_check.py DIR [GAMES_DIR]: fails when a file in DIR holds a piece (32 bytes that are not mostly one value) of any game's program, or converted code."""
import os, sys
top = sys.argv[1]; games = sys.argv[2] if len(sys.argv) > 2 else os.environ.get('SCREAMER_GAMES') or os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../../../RECOMP/_DISCS')
N = 32; pieces = {}
for p in ('Screamer/STARTH.EXE', 'Screamer 2/S2_3DFX.EXE', 'Screamer Rally/STRT3FX.EXE'):
    d = open(os.path.join(games, p), 'rb').read()
    for q in range(0, len(d)-N, N):
        b = d[q:q+N]
        if len(set(b)) > 12 and b not in b'0123456789abcdefghijklmnopqrstuvwxyz': pieces      # (C libraries hold that one as well).setdefault(b, (p, q))
# the pictures of the private version come from the games
art = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../art'); pics = [(f, open(os.path.join(art, f), 'rb').read()) for f in (os.listdir(art) if os.path.isdir(art) else [])]
ico = os.path.join(art, '../win/icon.ico'); pics += [('win/icon.ico', open(ico, 'rb').read())] if os.path.exists(ico) else []
bad = []; n = 0
for dp, _, fs in os.walk(top):
    for f in fs:
        p = os.path.join(dp, f)
        if os.path.islink(p): continue
        d = open(p, 'rb').read(); n += 1; hits = [pieces[d[q:q+N]] for q in range(len(d)-N) if d[q:q+N] in pieces]
        if len(hits) > 0: bad.append(f'{os.path.relpath(p, top)}: {len(hits)} pieces, first {hits[0]}')
        for name, pic in pics:
            if any(pic[k:k+200] in d for k in range(len(pic)//4, len(pic)*3//4, max(200, len(pic)//40))):      # (their beginnings hold colour profiles, which others have too)
                bad.append(f'{f}: the picture {name}')
        for w in (b'/Volumes/', b'/Users/', b'/private/tmp/'):
            if w in d: bad.append(f'{f}: a folder of this computer ({w.decode()})')
        if b'void f_' in d and f not in ('convert', 'convert.exe'): bad.append(f'{f}: converted code')
        if f.endswith(('.bin', '.code', '.made')): bad.append(f'{f}: should not be here')
print('\n'.join(bad) or f'nothing from the games in {n} files'); sys.exit(bool(bad) or not n)
