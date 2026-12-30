#!/usr/bin/env python3
"""recomplauncher_check.py [SCHEMA]: checks recomplauncher.json: against RecompLauncher's schema when its file is given
(docs/recomplauncher.schema.json there), and always against the launchers it describes (games, folders, settings, sizes)."""
import json, os, re, sys
top = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); read = lambda f: open(os.path.join(top, f), encoding='utf-8').read()
j = json.loads(read('recomplauncher.json')); bad = []
KNOWN = {'$ref', 'type', 'required', 'properties', 'additionalProperties', 'propertyNames', 'items', 'minItems', 'maxItems', 'uniqueItems', 'enum', 'const', 'pattern', 'minLength', 'maxLength',
         'minimum', 'maximum', 'exclusiveMinimum', 'anyOf', 'oneOf', 'allOf', 'not', 'if', 'then', 'else', 'dependencies', 'contains', 'description', 'default', 'examples', 'title', '$id', '$schema', 'definitions', 'deprecated', '$comment', 'format', 'maxProperties', 'minProperties'}
TYPES = {'object': dict, 'array': list, 'string': str, 'boolean': bool}

def check(v, s, at, root):
    """The errors of v against the schema s (JSON Schema draft 7, the words that this schema uses)."""
    if s is True: return []
    if s is False: return [f'{at}: not allowed']
    if '$ref' in s:
        t = root
        for k in s['$ref'][2:].split('/'): t = t[k]
        return check(v, t, at, root)
    e = [f'{at}: the schema uses {k}, which this check does not know' for k in s if k not in KNOWN]
    t = s.get('type')
    if t:
        ok = lambda t: (isinstance(v, (int, float)) and not isinstance(v, bool) and (t == 'number' or v == int(v))) if t in ('number', 'integer') else v is None if t == 'null' else isinstance(v, TYPES[t])
        if not any(ok(x) for x in (t if isinstance(t, list) else [t])): return e + [f'{at}: should be {t}']
    if 'enum' in s and v not in s['enum']: e.append(f'{at}: {v!r} is none of {s["enum"]}')
    if 'const' in s and v != s['const']: e.append(f'{at}: should be {s["const"]!r}')
    if isinstance(v, str):
        if 'pattern' in s and not re.search(s['pattern'], v): e.append(f'{at}: {v!r} does not match {s["pattern"]}')
        if len(v) < s.get('minLength', 0) or len(v) > s.get('maxLength', 1 << 30): e.append(f'{at}: length')
    if isinstance(v, (int, float)) and not isinstance(v, bool):
        if v < s.get('minimum', v) or v > s.get('maximum', v) or v <= s.get('exclusiveMinimum', v - 1): e.append(f'{at}: out of range')
    if isinstance(v, list):
        if len(v) < s.get('minItems', 0) or len(v) > s.get('maxItems', 1 << 30): e.append(f'{at}: number of items')
        if s.get('uniqueItems') and any(x in v[:i] for i, x in enumerate(v)): e.append(f'{at}: twice the same')
        if 'items' in s: e += [x for i, y in enumerate(v) for x in check(y, s['items'], f'{at}[{i}]', root)]
        if 'contains' in s and all(check(y, s['contains'], at, root) for y in v): e.append(f'{at}: lacks a needed item')
    if isinstance(v, dict):
        e += [f'{at}: {k} is missing' for k in s.get('required', []) if k not in v]
        if len(v) < s.get('minProperties', 0) or len(v) > s.get('maxProperties', 1 << 30): e.append(f'{at}: number of keys')
        for k, y in v.items():
            if 'propertyNames' in s: e += check(k, s['propertyNames'], f'{at}.{k} (name)', root)
            e += check(y, s.get('properties', {}).get(k, s.get('additionalProperties', True)), f'{at}.{k}', root)
        for k, d in s.get('dependencies', {}).items():
            if k in v: e += [f'{at}: {x} is missing' for x in d if x not in v] if isinstance(d, list) else check(v, d, at, root)
    if 'anyOf' in s and all(check(v, x, at, root) for x in s['anyOf']): e.append(f'{at}: fits none of anyOf')
    if 'oneOf' in s and sum(not check(v, x, at, root) for x in s['oneOf']) != 1: e.append(f'{at}: does not fit exactly one of oneOf')
    for x in s.get('allOf', []): e += check(v, x, at, root)
    if 'not' in s and not check(v, s['not'], at, root): e.append(f'{at}: fits what it must not')
    if 'if' in s: e += check(v, s.get('else' if check(v, s['if'], at, root) else 'then', True), at, root)
    return e

if len(sys.argv) > 1: schema = json.load(open(sys.argv[1], encoding='utf-8')); bad += check(j, schema, 'recomplauncher.json', schema)

# the same games, programs, settings and window sizes as in all three launchers
swift, others = read('launcher/Game.swift') + read('launcher/Settings.swift'), {f: read(f) for f in ('win/launcher.cpp', 'linux/launcher.cpp')}
for g, i in zip(j['games'], j['inputs']):
    if g['id'] != i['id'] or g['inputs'] != [i['id']] or g['args'] != [f'--play={g["id"]}', f'--game={{input:{g["id"]}}}'] or g['saves'] != ['{data}/' + g['name']]: bad.append(f'{g["id"]}: its parts do not fit together')
    for f, s in {'launcher': swift, **others}.items():
        for x in (g['id'], g['name']):
            if (x if f == 'launcher' and x == g['id'] else f'"{x}"') not in s: bad.append(f'{f} has no {x}')
if j['prepare']['program'] != j['start']['program'] or j['prepare']['args'] != ['--prepare'] + [f'--{g["id"]}={{input:{g["id"]}}}' for g in j['games']]: bad.append('prepare: not what the launchers understand')
for f, s in {'launcher': swift, **others}.items():
    if '"--prepare"' not in s: bad.append(f'{f} has no --prepare')
for s in j['settings']:
    keys = {**s['defaults'], **{k: v for c in s['choices'] for k, v in c['set'].items()}}
    for k, v in keys.items():
        sec, key = k.split('/')
        for f, t in {'launcher': swift, **others}.items():
            if key == 'upscale' and f != 'launcher': continue      # Mac only
            if f'"{sec}", "{key}"' not in t: bad.append(f'{f} has no setting {k}')
    for c in s['choices']:
        if 'video/window' in c['set']:
            w, h = c['set']['video/window'].split('x')
            for f, t in {'launcher': swift, **others}.items():
                if (f'.init({w}, {h})' if f == 'launcher' else f'{{{w}, {h}}}') not in t: bad.append(f'{f} has no window size {w}x{h}')
print('\n'.join(bad) or 'recomplauncher.json ok' + ('' if len(sys.argv) > 1 else ' (without the schema)')); sys.exit(bool(bad))
