"""Does RecompLauncher show a game with Easy Setup?   python check_easy_setup.py PATH ... [--online]
PATH: a recomplauncher.json, a finished release folder, or the release's .zip / .tar.gz (best: exactly the file that is uploaded). --online: first gets the launcher's newest rules from its public repository.
--self-test: the launcher's own cases (easy-setup-cases.json) and planted mistakes. Works for every console. Ends with 1 when something is wrong. Rules: docs/DEVELOPERS.md and SETUP-INPUTS.md of github.com/elripalda/RecompLauncher"""
import copy, json, re, sys, tarfile, urllib.request, zipfile
from pathlib import Path
sys.stdout.reconfigure(encoding='utf-8'); H = Path(__file__).resolve().parent; RAW = 'https://raw.githubusercontent.com/elripalda/RecompLauncher/HEAD/docs/'
def same(a, b): return type(a) is type(b) and a == b or (isinstance(a, (int, float)) and isinstance(b, (int, float)) and not isinstance(a, bool) and not isinstance(b, bool) and a == b)
KIND = {'object': dict, 'array': list, 'string': str, 'boolean': bool, 'null': type(None)}
def is_a(x, t): return isinstance(x, KIND[t]) if t in KIND else isinstance(x, (int, float)) and not isinstance(x, bool) and (t == 'number' or x == int(x))
def errors(x, s, root, at=''):                                         # the parts of JSON Schema that the launcher's file uses
    if s is True: return
    if s is False: yield f'{at or "/"}: not allowed'; return
    if '$ref' in s:
        t = root
        for k in s['$ref'].lstrip('#/').split('/'): t = t[k]
        yield from errors(x, t, root, at)
    if 'type' in s and not any(is_a(x, t) for t in ([s['type']] if isinstance(s['type'], str) else s['type'])): yield f'{at or "/"}: has to be {s["type"]}'; return
    if 'const' in s and not same(x, s['const']): yield f'{at}: has to be {s["const"]!r}'
    if 'enum' in s and not any(same(x, e) for e in s['enum']): yield f'{at}: {str(x)[:60]!r} is none of {s["enum"]}'
    for sub in s.get('allOf', []): yield from errors(x, sub, root, at)
    for k in ('anyOf', 'oneOf'):
        if k in s:
            r = [list(errors(x, sub, root, at)) for sub in s[k]]; n = sum(not e for e in r)
            if not n: yield from min(r, key=len)
            elif k == 'oneOf' and n > 1: yield f'{at}: fits several forms at once'
    if 'not' in s and not list(errors(x, s['not'], root, at)): yield f'{at or "/"}: a form that is not allowed ({json.dumps(s["not"])[:120]})'
    if 'if' in s: yield from errors(x, s.get('else' if list(errors(x, s['if'], root, at)) else 'then', True), root, at)
    if isinstance(x, str):
        if len(x) < s.get('minLength', 0) or len(x) > s.get('maxLength', 1 << 30): yield f'{at}: length {len(x)}'
        if 'pattern' in s and not re.search(s['pattern'], x): yield f'{at}: {x[:60]!r} does not fit {s["pattern"]}'
    elif isinstance(x, (int, float)) and not isinstance(x, bool):
        if x < s.get('minimum', x) or x > s.get('maximum', x) or ('exclusiveMinimum' in s and x <= s['exclusiveMinimum']): yield f'{at}: {x} is out of range'
    elif isinstance(x, list):
        if not s.get('minItems', 0) <= len(x) <= s.get('maxItems', 1 << 30): yield f'{at}: {len(x)} entries'
        if s.get('uniqueItems') and any(same(a, b) for i, a in enumerate(x) for b in x[:i]): yield f'{at}: something stands in it twice'
        if 'contains' in s and all(list(errors(v, s['contains'], root)) for v in x): yield f'{at}: a needed entry is missing'
        if 'items' in s:
            for i, v in enumerate(x): yield from errors(v, s['items'], root, f'{at}/{i}')
    elif isinstance(x, dict):
        for k in s.get('required', []):
            if k not in x: yield f'{at or "/"}: "{k}" is missing'
        P = s.get('properties', {}); A = s.get('additionalProperties', True)
        for k, v in x.items():
            if 'propertyNames' in s: yield from errors(k, s['propertyNames'], root, f'{at}/{k}')
            if k in P: yield from errors(v, P[k], root, f'{at}/{k}')
            elif A is False: yield f'{at}/{k}: this word is not known'
            elif isinstance(A, dict): yield from errors(v, A, root, f'{at}/{k}')
def easy(d):                                                           # profile.rs, easy_setup: a program to start, and the player's copy
    return bool(d.get('start')) and (bool(d.get('game')) or any(i.get('role', 'game') in ('game', 'disc') and not i.get('optional') and not i.get('shared') for i in d.get('inputs', [])))
def check(d, names, schema):                                           # names: the files beside it, None = not known
    bad = list(dict.fromkeys(errors(d, schema, schema))) if isinstance(d, dict) else ['it is no object']; d = d if isinstance(d, dict) else {}
    if not d.get('start'): bad.append('"start" is missing: no Easy Setup')
    elif not easy(d): bad.append('no required input of the role "game" or "disc" (and no "game"): no Easy Setup')
    if names is not None:
        low = {n.lower(): n for n in names}
        for part in ('start', 'prepare'):
            p = (d.get(part) or {}).get('program') if isinstance(d.get(part), dict) else None; p = [p] if isinstance(p, str) else p or []
            if p and not any(q.replace('\\', '/').lower() in low for q in p): bad.append(f'{part}: none of {p} is in the release')
            bad += [f'{part}: {q} is written {low[q.lower()]} in the release (Linux and the Steam Deck see a difference)' for q in p if q.lower() in low and low[q.lower()] != q]
    return bad
def read(path):                                                        # (text of the file, names beside it) or a sentence that says what is wrong
    p = Path(path)
    if p.is_dir(): f = p / 'recomplauncher.json'; return (f.read_text('utf8'), [q.relative_to(p).as_posix() for q in p.rglob('*') if q.is_file()]) if f.is_file() else 'there is no recomplauncher.json at the top of the folder'
    if p.suffix == '.json': return p.read_text('utf8'), None
    z = zipfile.ZipFile(p) if p.suffix == '.zip' else tarfile.open(p); N = [n for n in (z.namelist() if p.suffix == '.zip' else [m.name for m in z.getmembers() if m.isfile()]) if not n.endswith('/')]; N = {re.sub(r'^\./', '', n): n for n in N}; tops = {n.split('/')[0] for n in N}
    top = tops.pop() + '/' if len(tops) == 1 and not any('/' not in n for n in N) else ''      # one folder around everything: the launcher takes it off (install.rs, root)
    if top + 'recomplauncher.json' not in N: return 'recomplauncher.json does not lie at the top of the archive (one folder around everything is allowed)'
    b = z.read(N[top + 'recomplauncher.json']) if p.suffix == '.zip' else z.extractfile(N[top + 'recomplauncher.json']).read(); return b.decode('utf8'), [n[len(top):] for n in N]
def one(path, schema):
    r = read(path)
    if isinstance(r, str): return [r]
    try: d = json.loads(r[0])
    except ValueError as e: return [f'the file cannot be read, the launcher skips it whole: {e}']
    return check(d, r[1], schema)
def main(a):
    if '--online' in a or not (H / 'recomplauncher.schema.json').exists():
        for f, u in (('recomplauncher.schema.json', 'recomplauncher.schema.json'), ('easy-setup-cases.json', 'easy-setup-cases.json')):
            b = urllib.request.urlopen(RAW + u, timeout=20).read(); json.loads(b); old = (H / f).read_bytes() if (H / f).exists() else b''
            if b.replace(b'\r', b'') != old.replace(b'\r', b''): (H / f).write_bytes(b); print('newer rules taken over:', f)
    schema = json.loads((H / 'recomplauncher.schema.json').read_text('utf8')); wrong = 0
    if '--self-test' in a:
        C = json.loads((H / 'easy-setup-cases.json').read_text('utf8')); C = C if isinstance(C, list) else C['cases']; n = 0
        for c in C: d = c.get('file') or c.get('profile') or c.get('json'); ok = easy(d) == c['easy']; n += ok; ok or print('WRONG', c['name'])
        good = {'format': 1, 'inputs': [{'id': 'game', 'role': 'game', 'label': 'Your disc', 'formats': [{'type': 'file', 'extensions': ['iso']}]}], 'start': {'program': ['Game.exe'], 'args': ['{input:game}']}}; wrong += n != len(C)
        def with_(f): d = copy.deepcopy(good); f(d); return d
        M = [with_(lambda d: d.pop('start')), with_(lambda d: d.pop('format')), with_(lambda d: d.update(inpts=[])), with_(lambda d: d['inputs'][0].update(optional=True)), with_(lambda d: d['inputs'][0].update(role='gmae')), with_(lambda d: d['start'].update(program=['Other.exe'])), with_(lambda d: d['start'].update(program=['game.exe'])), with_(lambda d: d['inputs'][0].pop('label')), with_(lambda d: d.update(format='1')), []]
        g = check(good, ['Game.exe'], schema); m = [bool(check(x, ['Game.exe'], schema)) for x in M]; wrong += bool(g) + (not all(m)); print(f"the launcher's own cases: {n} of {len(C)}; the good file: {'right' if not g else g}; planted mistakes found: {sum(m)} of {len(M)} {[i for i, x in enumerate(m) if not x] or ''}")
    for p in (x for x in a if not x.startswith('--')):
        e = one(p, schema); wrong += bool(e); print(('WRONG ' if e else 'right ') + str(p)); [print('     ', x[:300]) for x in e[:12]]
    return bool(wrong)
if __name__ == '__main__': sys.exit(main(sys.argv[1:]) if len(sys.argv) > 1 else __doc__)
