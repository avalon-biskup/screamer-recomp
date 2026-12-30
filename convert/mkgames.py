#!/usr/bin/env python3
"""mkgames.py: writes convert/games.cpp from tools/games/*.py, so that the addresses are kept in one place only."""
import os, sys, re
top = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); sys.path.insert(0, top+'/tools/games')
import common
q = lambda s: '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'
class Rec:       # stands for a patch: the steps it consists of, in the order they are applied
    def __init__(s, steps): s.steps = steps
def patch(P, addrs, old, new):
    for a in addrs: P[a] = Rec([f'rep({q(old)}, {q(new)})'])
def before(P, a, code): P[a] = Rec((P[a].steps if a in P else []) + [f'pre({q(code)})'])
def frustum(P, x, z, shifts):
    for a in x: P[a] = Rec(['wrap("corner_x")'])
    for a in z: P[a] = Rec(['wrap("corner_z")'])
    for a in shifts: P[a] = Rec(['rep("(0xeu)", "(0xcu)")'])
common.patch, common.before, common.frustum = patch, before, frustum
common.mixer.__globals__['before'] = before
out = ['// Made by convert/mkgames.py from tools/games/*.py: do not edit', '#include "games.h"', '#include <cstdio>', '#include <cstdlib>',
 'static void bad(const std::string &s) { fprintf(stderr, "patch does not fit: %s\\n", s.c_str()); exit(4); }',
 'static Patch rep(std::string a, std::string b) { return [=](std::string s) { size_t p = 0; bool any = false; while ((p = s.find(a, p)) != s.npos) { s.replace(p, a.size(), b); p += b.size(); any = true; } if (!any) bad(s); return s; }; }',
 'static Patch pre(std::string c) { return [=](std::string s) { return c + s; }; }',
 '// c.r[N]=X;  ->  c.r[N]=f(X);',
 'static Patch wrap(std::string f) { return [=](std::string s) { if (s.size() < 9 || s.compare(0, 4, "c.r[") || s.compare(5, 2, "]=") || s.back() != \';\') bad(s); return s.substr(0, 7) + f + "(" + s.substr(7, s.size() - 8) + ");"; }; }',
 '[[maybe_unused]] static Patch both(Patch a, Patch b) { return [=](std::string s) { return b(a(s)); }; }',
 'bool game_info(const std::string &id, Game &g) {', '    g = {}; g.name = id;']
for n in ('screamer1', 'screamer2', 'rally'):
    ns = {}; exec(open(f'{top}/tools/games/{n}.py').read(), ns)
    assert not ns['LABELS'] and not ns['NOENTRY'], 'not supported by the converter'
    out.append(f'    if (id == "{n}") {{')
    thunks = sorted((int(m[1]), a) for a, c in ns['HOOKS'].items() if (m := re.fullmatch(r'glide_call\((\d+)\);return;', c)))
    if thunks:
        base = thunks[0][1]; assert all(a == base+5*i for i, a in thunks) and [i for i, _ in thunks] == list(range(len(thunks)))
        out.append(f'        for (uint32_t i = 0; i < {len(thunks)}; i++) g.hooks[{base:#x} + i*5] = "glide_call(" + std::to_string(i) + ");return;";')
    for a, c in ns['HOOKS'].items():
        if not c.startswith('glide_call('): out.append(f'        g.hooks[{a:#x}] = {q(c)};')
    groups = {}
    for a, p in ns['PATCHES'].items():
        e = p.steps[0]
        for s in p.steps[1:]: e = f'both({e}, {s})'
        groups.setdefault(e, []).append(a)
    for e, l in groups.items(): out.append(f'        for (uint32_t a : {{{", ".join(f"{a:#x}" for a in l)}}}) g.patches[a] = {e};')
    out.append(f'        g.entries = {{{", ".join(hex(a) for a in ns["ENTRIES"])}}};')
    out.append('        g.ds_dyn = {' + ', '.join(f'{{{a:#x}, {b:#x}}}' for a, b in ns['DS_DYN']) + '};')
    out.append(f'        g.hot = {{{", ".join(hex(a) for a in ns.get("HOT", ()))}}};'); out.append('        return true;'); out.append('    }')
out += ['    return false;', '}', '']
p = os.path.join(top, 'convert/games.cpp'); s = '\n'.join(out)
if not os.path.exists(p) or open(p).read() != s: open(p, 'w').write(s)
# the headers that the converted code needs
raw = lambda s: ''.join(f'R"~~({s[k:k+12000]})~~"' for k in range(0, len(s), 12000))
names = ('cpu.h', 'game.h', 'hot.h'); s = '// Made by convert/mkgames.py from runtime/*.h: do not edit\n#include "headers.h"\nconst std::map<std::string, std::string> headers = {\n' + ''.join(f'{{"{n}", {raw(open(f"{top}/runtime/{n}").read())}}},\n' for n in names) + '};\nconst std::map<std::string, std::string> need_lists = {\n' + ''.join(f'{{"{n}", {raw(open(f"{top}/convert/needs/{n}.def").read())}}},\n' for n in ('screamer1', 'screamer2', 'rally')) + '};\n'
p = os.path.join(top, 'convert/headers.cpp')
if not os.path.exists(p) or open(p).read() != s: open(p, 'w').write(s)
