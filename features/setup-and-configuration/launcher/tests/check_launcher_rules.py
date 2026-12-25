"""What RecompLauncher's papers ask beyond the schema (check_manifest.py):  python check_launcher_rules.py MANIFEST OPTIONS_CPP [RELEASE_FOLDER] [SETTINGS_INI]
MANIFEST: recomplauncher.json. OPTIONS_CPP: launcher/src/options.cpp, which knows the names of keys. SETTINGS_INI: one that the game has written: every row must have its line there (in the first part of that name). Then it plants mistakes and expects each to be found."""
import copy, json, re, sys
from pathlib import Path
if len(sys.argv) < 3: sys.exit(__doc__)
M = json.loads(Path(sys.argv[1]).read_text('utf8')); CPP = Path(sys.argv[2]).read_text('utf8'); REL = Path(sys.argv[3]) if len(sys.argv) > 3 and sys.argv[3] != '-' else None; INI = Path(sys.argv[4]).read_text('utf8') if len(sys.argv) > 4 else None
KEYS = {n.lower() for n in re.findall(r'\{ "([^"]+)", (?:VK_\w+|0x\w+|\d+|\'.\') \}', CPP[CPP.index('kKeys[]'):CPP.index('int vk_from_key')])} | {'wheel up', 'wheel down', 'none'}
def key_known(n): n = n.strip(); return len(n) == 1 and n.isalnum() or bool(re.fullmatch(r'F([1-9]|1[0-2])|Numpad \d', n)) or n.lower() in KEYS
PRESSED = ['Space', 'Return', 'Escape', 'Tab', 'Backspace', 'Shift', 'Ctrl', 'Alt', 'Up', 'Down', 'Left', 'Right', 'Mouse Left', 'Mouse Right', 'Mouse Middle', 'Mouse 4', 'Mouse 5', 'Wheel Up', 'Wheel Down', 'A', '7', 'F5']      # DEVELOPERS.md, "Key bindings"
def look(m):
    bad = []; no = bad.append; ids = {i['id']: i for i in m.get('inputs', [])}; places = []
    if 'game' in m: no('the old field game')
    g = [i for i in ids.values() if i.get('role', 'game') == 'game']
    if len(g) != 1 or g[0]['id'] != 'game' or g[0].get('optional'): no('one required input game')
    elif not (g[0].get('check', {}).get('ids') or g[0].get('dumps')): no('no check that tells which copy it is')
    for i in ids.values():
        if i.get('role') == 'other' and set(i) & {'check', 'dumps', 'extract', 'sha256', 'contains'}: no(f'{i["id"]}: role other with a check')
    if not m.get('start', {}).get('program'): no('no start')
    for part in ('start', 'prepare'):
        a = m.get(part, {}).get('args', [])
        for k, x in enumerate(a):
            for n in re.findall(r'\{input:([\w-]+)\}', x):
                if n not in ids: no(f'{part}: unknown input {n}')
                elif ids[n].get('optional') and x.startswith('{'): no(f'{part}: the optional input {n} needs its option in the same argument')
            places += re.findall(r'\{(?:documents|local|config|appdata|home)\}', x)
    if 'prepare' in m and not m['prepare'].get('done'): no('prepare without done')
    paths = m.get('saves', []) + m.get('prepare', {}).get('done', []) + [p[k] for f in list(m.get('folders', {}).values()) + [c['file'] for c in m.get('config', [])] for p in f for k in p if k in ('path', 'if')]
    for p in paths + places:
        if not p.startswith(('{install}', '{data}')) or '..' in p.split('/'): no(f'outside {{install}} and {{data}}: {p}')
    if not m.get('saves'): no('no saves')
    for p in m.get('saves', []):
        if '*' in p.rsplit('/', 1)[0]: no(f'* in a folder: {p}')
        if p.rstrip('/').startswith('{data}/user/upscalers') or p.rstrip('/') in ('{data}', '{data}/user'): no(f'{p} would take the files of the upscalers along, which nobody may pass on')
        if '{data}/user/setup.ini'.startswith(p.rstrip('/')) : no(f'{p} would take setup.ini along, which holds the folders of one PC')
    for a in m.get('actions', []):
        for k in ('open', 'clear'):
            if k in a and a[k].split('/')[0] not in m.get('folders', {}): no(f'action {a["id"]}: no folder {a[k]}')
    for c in ('3', '4'):
        if c in m.get('exit_codes', {}): no(f'exit code {c} is a failure of the game itself: a text here would hide the crash report')
    if m.get('exit_codes', {}).get('0') != 'ok': no('exit code 0 is not ok')
    if 'windows' not in m.get('system', {}): no('no system')
    for c in m.get('config', []):
        if c.get('new'): no('first settings of the launcher: the game chooses them itself, by the display and the card')
        for k, v in c.get('new', {}).items():
            if not any(x.get('set') == {k: v} for s in m.get('settings', []) for x in s.get('choices', [])): no(f'the first setting {k} = {v} is no choice')
    for s in m.get('settings', []):
        if re.search(r'restart|next start|starts again', s.get('help', ''), re.I): no(f'{s["id"]}: speaks of a restart, but a row in the launcher always counts from the next Play')
        for k in {k for c in s.get('choices', []) for k in c.get('set', {})} | {a['key'] for a in s.get('bindings', {}).get('actions', [])}:
            if k not in s.get('defaults', {}): no(f'{s["id"]}: no default for {k}')
            if INI is not None:
                part, name = k.split('/', 1); t = re.search(rf'(?ms)^\[{re.escape(part)}\]\s*$(.*?)(?=^\[|\Z)', INI)
                if not t or not re.search(rf'(?m)^{re.escape(name)}\s*=', t[1]): no(f'{s["id"]}: the game writes no {k}')
        for c in s.get('choices', []):
            if set(c.get('set', {})) != set(s.get('defaults', {})): no(f'{s["id"]}: {c["label"]} does not set what the others set')
        if 'choices' in s and s['defaults'] not in [c['set'] for c in s['choices']]: no(f'{s["id"]}: the default is no choice')
        if b := s.get('bindings'):
            for n in PRESSED:
                if not key_known(b.get('names', {}).get(n, n)): no(f'the game does not know the key {b.get("names", {}).get(n, n)!r} ({n})')
            for k, v in s['defaults'].items():
                if not all(map(key_known, v.split(','))): no(f'default of {k}: {v}')
    return bad
bad = look(M)
if REL:
    for p in ('recompdata', 'data', 'user', 'portable.txt', 'settings.ini'):
        if (REL / p).exists(): bad.append(f'the release has {p}')
    for part in ('start', 'prepare'):
        if not any((REL / p).is_file() for p in M[part]['program']): bad.append(f'{part}: no such program in the release')
    if json.loads((REL / 'recomplauncher.json').read_text('utf8')) != M: bad.append('the release has another manifest')
print(*bad or ['the manifest keeps the rules of RecompLauncher'], sep='\n')
def keys(m): return next(s for s in m['settings'] if 'bindings' in s)
P = [lambda c: c['inputs'][0].pop('check'), lambda c: c.update(saves=['{data}/user']), lambda c: c['exit_codes'].update({'3': 'x'}), lambda c: keys(c)['bindings']['names'].pop('Mouse Left'), lambda c: keys(c)['bindings']['names'].update(Shift='Shift'), lambda c: c['prepare']['args'].append('{input:update}'), lambda c: c['prepare'].pop('done'),
     lambda c: c['folders'].pop('run'), lambda c: c['saves'].append('{documents}/x'), lambda c: c['saves'].append('{data}/../x'), lambda c: c['settings'][0].update(help='Needs a restart.'), lambda c: c['settings'][0]['defaults'].clear(), lambda c: c['start']['args'].append('--x={input:dlc}'), lambda c: c['inputs'][2].update(check={'file': 'x'}), lambda c: c.pop('system'), lambda c: c['config'][0].update(new={'picture/fps': '61'}), lambda c: c['saves'].append('{data}/user/upscalers')]
found = 0
for n, f in enumerate(P):
    c = copy.deepcopy(M)
    try: f(c); right = len(look(c)) > len(look(M))
    except KeyError: right = False                                    # what the mistake would take away is not there at all
    if right: found += 1
    else: print('planted mistake', n + 1, 'was not found')
print(f'{found} of {len(P)} planted mistakes found'); sys.exit(bool(bad) or found != len(P))
