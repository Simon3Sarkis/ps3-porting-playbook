"""What a block hands over to the next one (edge() in tools/spu/translate.py): python tests/spu/edge_test.py        no game, no compiler, some seconds
The next block may take for granted that a number is not greater than its limit. A constant with infinity or NaN in it has no size (None): it must be looked at, which sends it to the plain version.
It was once let through without a look, and the translator's own proof then ended the whole translation ("an entry"). First edge() alone, then a program of our own through the translator: a loop at its entry that adds r3 to itself and then puts a constant there."""
import json, struct, subprocess, sys, tempfile
from collections import defaultdict
from pathlib import Path
from types import SimpleNamespace
K = Path(__file__).resolve().parents[2]; sys.path[:0] = [str(K / 'tools/spu'), str(K / 'tools'), str(K / 'tests/spu')]; import translate; from fuzz import enc; bad = 0
C = next(c for c in vars(translate).values() if isinstance(c, type) and 'edge' in vars(c)); REG = 5; BIT = 1 << REG
def looks(size, limit):
    seen = []; fact = lambda s: (None, None, None, s, 0)
    s = SimpleNamespace(assume={8: {REG: fact(limit)}}, f=SimpleNamespace(live={8: BIT}), want={8: {}}, who={8: defaultdict(lambda: 'who')}, free={8}, get=lambda r: fact(size), look=lambda a, r, e, w: seen.append((r, e)), cv=lambda r: seen.append('cv'))
    C.edge(s, 4, 8); return seen
for size, limit, want, what in ((3.0, 2.0, [(REG, 2.0)], 'greater than the limit: looked at'), (1.0, 2.0, [], 'within the limit: nothing to do'), (None, 2.0, [(REG, 2.0)], 'no size (infinity or NaN): looked at')):
    try: got = looks(size, limit)
    except TypeError as e: got = f'ended with {e}'
    ok = got == want; bad += not ok; print('ok  ' if ok else 'BAD ', what, '' if ok else got)
def program(high):  # -> how the translator ended, whether its quick version looks at r3 before it goes round, what it said last
    w = [enc('ila', 2, i=1 + k) for k in range(4)] + [0x40, 0, 0, 0x40, 0xC0DEC0DE, 4, 0x4000, 4] + [0] * 4 + [enc('fa', 4, 3, 3), enc('ilhu', 3, i=high), enc('ai', 5, 5, i=-1), enc('brnz', 5, i=-3), enc('ori', 3, 4, i=0), enc('bi', 0, 0), 0x3FFE, 0x3FFE]
    w[5] = 4 * len(w); b = struct.pack(f'>{len(w)}I', *w)
    with tempfile.TemporaryDirectory() as T:
        T = Path(T); (T / 'm.bin').write_bytes(b); json.dump(dict(programs=[dict(kind='module', file=0, va=0x100000, size=len(b), entry=0x4040, image='m.bin', loads=[dict(at=0x4000, file=0, bytes=len(b), memory=len(b), code=True)])]), open(T / 'index.json', 'w'))
        r = subprocess.run([sys.executable, '-B', str(K / 'tools/spu/translate.py'), str(T), str(T / 'g')], capture_output=True, text=True); text = ''.join(p.read_text('utf8') for p in (T / 'g').glob('*.cpp'))
    return r.returncode, 'SPU_LOOK("p00", "4040", 3, r3, ' in text, ((r.stdout + r.stderr).strip().split('\n') or [''])[-1]
for high, look, what in ((0x3F80, False, 'a loop that puts 1.0 there: translated, no look'), (0x7F80, True, 'a loop that puts infinity there: translated, looked at'), (0x7FC0, True, 'a loop that puts a NaN there: translated, looked at')):
    code, seen, last = program(high); ok = not code and seen == look; bad += not ok; print('ok  ' if ok else 'BAD ', what, '' if ok else f'   but it ended with {code}, look: {seen}: {last}')
print('all right' if not bad else f'{bad} bad'); sys.exit(bad != 0)
