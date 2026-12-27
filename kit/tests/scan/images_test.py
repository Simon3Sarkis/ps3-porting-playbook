"""The list of raw SPU images (tools/scan/spu_programs.py --images) on a made-up executable: python tests/scan/images_test.py [spu_programs.py]        no game, a few seconds
What the list describes is taken with its place and entry and is no longer unknown; a line for another image, or one that makes no sense, stops everything."""
import hashlib, json, os, struct, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
TOOL = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path(__file__).resolve().parents[2] / 'tools/scan/spu_programs.py'; bad = 0
def say(ok, what): global bad; bad += not ok; print('ok  ' if ok else 'BAD ', what)
W = lambda *x: struct.pack(f'>{len(x)}I', *x)
raw = lambda n, words: W(*(0x42000000 | (0x100 + 7 * n + k) << 7 | 2 for k in range(4)), *[0x40200000] * words, 0x35000000, *[0] * (-(words + 1) % 4))
A, B = raw(1, 40), raw(2, 90); b = bytearray(0x400); b[0x200:0x204] = b'\x4e\x80\x00\x20'; at = []
for x in (A, B): at.append(len(b)); b += x; b += bytes(-len(b) % 128)
end = len(b); b += bytes(-len(b) % 0x1000); two = len(b); b += W(0x10000 + at[0], 0x10000 + at[1]); stop = len(b); sh = stop + 7 & ~7; b += bytes(sh - stop) + bytes(64) + struct.pack('>IIQQQQIIQQ', 0, 1, 6, 0x10200, 0x200, 0x200, 0, 0, 4, 0)
seg = [(1, 5, 0, 0x10000, 0, end, end, 0x10000), (1, 6, two, 0x900000, 0, stop - two, stop - two, 0x10000), (0x60000001, 4, 0, 0, 0, 0, 0, 8)]
b[:64] = b'\x7fELF\2\2\1' + bytes(9) + struct.pack('>HHIQQQIHHHHHH', 2, 21, 1, 0x900000, 64, sh, 0, 64, 56, 3, 64, 2, 0); b[64:64 + 168] = b''.join(struct.pack('>IIQQQQQQ', *s) for s in seg)
def line(k, x, kind='module', place='3000', entry=None, move=0, sha=None): return f'{0x10000 + at[k] + move:X} {len(x):X} {sha or hashlib.sha1(x).hexdigest()} {kind} {place} {entry or place} ; why'
def run(text, b=b):
    with tempfile.TemporaryDirectory() as T:
        T = Path(T); (T / 'x.elf').write_bytes(b); (T / 'l.txt').write_text('; a list\n\n' + text); r = subprocess.run([sys.executable, '-I', '-B', str(TOOL), str(T / 'x.elf'), str(T / 'o'), '--images', str(T / 'l.txt')], capture_output=True, text=True)
        return r.returncode, r.stdout + r.stderr, json.loads((T / 'o/index.json').read_text()) if r.returncode == 0 else None
good = {'both': line(0, A) + '\n' + line(1, B, 'policy', 'A00'), 'one': line(1, B, place='4000', entry='4010'), 'none': ''}
wrong = {'another image': line(0, A, sha='0' * 40), 'moved': line(0, A, move=16), 'outside of the program': line(0, A, move=0x500000), 'twice': line(0, A) + '\n' + line(0, A), 'unknown kind': line(0, A, 'thing'), 'policy at 3000': line(0, A, 'policy'),
         'place not on 16': line(0, A, place='3004'), 'entry not on 4': line(0, A, entry='3002'), 'entry outside': line(0, A, entry='5000'), 'before local store': line(0, A, place='-10', entry='0'), 'beyond local store': line(0, A, place='3FFF0'), 'a word missing': line(0, A).split(' module')[0], 'a word too many': line(0, A).replace(' ;', ' 0 ;')}
with ThreadPoolExecutor(4) as x: got = dict(zip([*good, *wrong], x.map(run, [*good.values(), *wrong.values()])))
r = {k: got[k][2] or {} for k in good}; brief = lambda j: [(p['kind'], p['file'], p['size'], p.get('entry'), (p.get('loads') or [{}])[0].get('at')) for p in j.get('programs', [])]; odd = lambda j: [u['file'] for u in j.get('unknown', [])]
say([(k, f, s) for k, f, s, *_ in brief(r['both'])] == [('module', at[0], len(A)), ('policy', at[1], len(B))] and not odd(r['both']), 'both are known, none is left')
say(brief(r['one']) == [('module', at[1], len(B), 0x4010, 0x4000)] and odd(r['one']) == [at[0]], 'one is known with place and entry, the other stays unknown')
c = bytearray(b); j = at[1]; c[j:end] = bytes(end - j); c[j + 0x20:j + 0x24] = W(0xA5A5A5A5); c[j + 0x30:j + 0x3C] = b'JOBCRT Ver13'; c[j + 0xE0:j + 0xF0] = b'%SPURS JOB INFO%'      # the same with a SPURS job of 100 bytes in place of the second image: jobs are found after the list was read
piece = lambda move, n: line(1, c[j + move:j + move + n], move=move)
q = run(piece(-0x40, 0x40) + '\n' + piece(0x100, 0x20), c); say([(k, f, s) for k, f, s, *_ in brief(q[2] or {})] == [('module', j - 0x40, 0x40), ('job', j, 0x100), ('module', j + 0x100, 0x20)], 'images that touch a job at both ends: all three are known')
for what, text in {'inside a job': piece(0x80, 0x50), 'a job begins inside it': piece(-0x40, 0x50)}.items(): q = run(text, c); say(q[0] != 0 and 'images, line 3' in q[1], f'refused: {what}' + ('' if q[0] else '   but it was taken'))
say(brief(r['none']) == [] and odd(r['none']) == at, 'an empty list changes nothing')
with tempfile.TemporaryDirectory() as T:                                # as translate_game.py does it for a game of two programs: the list holds for the first one only
    T = Path(T); K = Path(__file__).resolve().parents[2]; (T / 'exe/game').mkdir(parents=True); (T / 'exe/game/x.elf').write_bytes(b); (T / 'exe/game/y.elf').write_bytes(b); (T / 'images.txt').write_text(line(0, A) + '\n'); s = hashlib.sha1(b).hexdigest()
    program = lambda n, f, more='': f'[program {n}]\nstart = /dev_bdvd/{f}\nfile = exe/game/{f}.elf\nsha1 = {s}\nbytes = {len(b)}\nfrom = disc {f}\ncode = generated/ppu{more}\nspu = exe/game/spu{more}\n'
    (T / 'game.txt').write_text('[game]\ntitle = A\ntitle_id = ABCD12345\nprogram = A\nshort_name = A\nversion = 1\nicon = a.ico\nedition = a\nedition_short = a\nwhat_to_bring = a\n' + program('one', 'x') + program('two', 'y', '_two') + '[system]\nversion = 01.02\n[disc]\nlongest_name = 60\n[spu]\nimages = images.txt\n')
    q = subprocess.run([sys.executable, '-B', str(K / 'tools/translate_game.py'), 'images'], cwd=T, env={**os.environ, 'PORT_GAME': str(T)}, capture_output=True, text=True); f = [T / f'exe/game/spu{x}/index.json' for x in ('', '_two')]; n = [brief(json.loads(x.read_text())) if x.exists() else None for x in f]
    say(q.returncode == 0 and n == [[('module', at[0], len(A), 0x3000, 0x3000)], []], 'game.txt names the list: the first program gets it, the second does not' + ('' if q.returncode == 0 else '   ' + (q.stdout + q.stderr)[-300:]))
for k in wrong: say(got[k][0] != 0 and 'images, line' in got[k][1], f'refused: {k}' + ('' if got[k][0] else '   but it was taken'))
print('all right' if not bad else f'{bad} bad'); sys.exit(bad != 0)
