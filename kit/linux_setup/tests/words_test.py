"""words_test.py ENGINE GAME [--list]     every text of the setup is there in French and Spanish, with the same places for names, and none too many"""
import ast, json, re, sys
from pathlib import Path
E, G = map(Path, sys.argv[1:3]); K = {}
for d in (E, G):
    for f in sorted(d.glob('*.py')):
        for n in ast.walk(ast.parse(f.read_text('utf8'))):
            if isinstance(n, ast.Call) and getattr(n.func, 'id', '') == '_' and n.args and isinstance(n.args[0], ast.Constant): K.setdefault(n.args[0].value, (d, f.name))
            if isinstance(n, ast.Assign) and getattr(n.targets[0], 'id', '') == 'STEPS' and isinstance(n.value, ast.Call):
                for k in n.value.keywords: K.setdefault(k.value.value, (d, f.name))
if '--list' in sys.argv:
    for k, (d, f) in K.items(): print(('G ' if d == G else 'E ') + json.dumps(k, ensure_ascii=False))
    sys.exit()
bad = 0
for l in ('fr', 'es'):
    T = {}
    for d in (E, G):
        p = d / f'words_{l}.json'; t = json.loads(p.read_text('utf8')) if p.is_file() else {}; mine = {k for k, (w, _f) in K.items() if w == d}
        for k in t.keys() - K.keys(): bad += 1; print(l, 'nobody asks for:', k[:80])
        T |= t
    for k in K:
        v = T.get(k)
        if v is None: bad += 1; print(l, 'missing:', k[:90])
        elif sorted(re.findall(r'\{\w+\}', k)) != sorted(re.findall(r'\{\w+\}', v)): bad += 1; print(l, 'other names in:', k[:80])
print(len(K), 'texts,', bad, 'wrong'); sys.exit(bool(bad))
