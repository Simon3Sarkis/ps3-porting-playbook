"""Every SPU instruction the game uses, translated and interpreted, against model.py: python run.py [--seed N] [--per-form N] [--cases N] [--mutant N]"""
import argparse, collections, concurrent.futures as cf, json, os, random, struct, subprocess, sys, time
from fractions import Fraction as Q
from pathlib import Path
import numpy as np
K = Path(__file__).resolve().parents[2]; sys.path[:0] = [str(Path(__file__).parent), str(K / 'tools/spu'), str(K / 'tools')]; import where; GAME = where.need_game()
import game_file, isa, model, translate
T = GAME / 'build/tests/spu'; CL = where.CLANG_CL
FLAGS = ['-nologo', '-std:c++20', '-O2', '-EHsc', '-D_CRT_SECURE_NO_WARNINGS', '-DTMX_SPU_EVERY_CHANNEL', '-arch:AVX2', '-clang:-ffp-contract=off', '-clang:-frounding-math']
CASE = np.dtype([('h', '<u4', 8), ('v', 'V16', 4)]); RESULT = np.dtype([('t', 'V16'), ('others', '<u4'), ('stored', '<u4'), ('at', '<u4'), ('pc', '<u4'), ('fpscr', '<u4'), ('halt', '<u4'), ('channel', '<u4'), ('value', '<u4'), ('interrupts', '<u4'), ('pad', '<u4', 3), ('data', 'V16')])
PC = 0x1000; STEP_ONLY = isa.BRANCH | translate.IND | {'bisl'} | set(translate.HALT); SKIP = {'stop', 'stopd', 'iret'} | translate.UNKNOWN
def words():
    f = T / 'words.json'
    if f.exists(): return {k: v for k, v in json.load(open(f)).items()}
    seen = collections.defaultdict(set)
    for d in dict.fromkeys(Path(GAME, x.spu) for x in game_file.of(GAME).programs if x.spu):      # a game may have several programs, each with SPU code of its own
        for n, p in enumerate(json.load(open(d / 'index.json'))['programs']):
            s = translate.Program(n, p, d)
            for a in s.code: seen[s.ins[a].op].add(s.mem[a])
    out = {k: sorted(v) for k, v in seen.items()}; json.dump(out, open(f, 'w')); return out
def rare():  # what the game does not use but the translator claims to handle, with made-up registers
    g = random.Random(3); out = {}
    for t, shift in ((isa.RR, 21), (isa.RI7, 21), (isa.RI8, 22), (isa.RI16, 23), (isa.RI10, 24), (isa.RI18, 25), (isa.RRR, 28)):
        for k, op in t.items(): out[op] = [k << shift | g.getrandbits(shift) for _ in range(6)]
    out['bisl'].append(0x1a9 << 21 | 9 << 7 | 9)   # the target register also takes the return address
    out['bisl'] = out['bisl'][::-1]; return out
FE = [0, 0x80000000, 0x3F800000, 0xBF800000, 0x7F800000, 0xFF800000, 0x7FFFFFFF, 0xFFFFFFFF, 0x7FC00000, 1, 0x807FFFFF, 0x00800000, 0x00FFFFFF, 0x7F7FFFFF, 0x7F000000, 0x4F000000, 0xCF000000, 0x4F800000, 0x3F000000, 0x3FC00000]
IE = [0, 1, 2, 7, 8, 15, 16, 31, 32, 63, 64, 127, 128, 255, 0x7FFF, 0x8000, 0xFFFF, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0xFFFFFFF0]
def single(g):
    k = g.random()
    if k < .2: return g.choice(FE)
    if k < .7: return g.getrandbits(1) << 31 | g.randrange(115, 140) << 23 | g.getrandbits(23)
    if k < .85: return g.getrandbits(1) << 31 | g.choice([1, 2, 24, 60, 64, 66, 190, 191, 192, 230, 253, 254, 255]) << 23 | g.getrandbits(23)
    return struct.unpack('>I', struct.pack('>f', g.randrange(-64, 64) / 4))[0]
def double(g):
    k = g.random()
    if k < .15: return g.choice([0, 1 << 63, 0x7FF0 << 48, 0xFFF0 << 48, 0x7FF8 << 48, 1, 0x3FF0 << 48, 0x0010 << 48, 0x7FEF << 48, (1 << 63) - 1])
    if k < .5: return g.getrandbits(1) << 63 | g.randrange(1000, 1046) << 52 | g.getrandbits(52)
    if k < .7: return g.getrandbits(1) << 63 | g.choice([1, 2, 500, 511, 512, 870, 896, 897, 1150, 1151, 1535, 2045, 2046]) << 52 | g.getrandbits(52)
    return struct.unpack('>Q', struct.pack('>d', g.randrange(-99, 99) / 8))[0]
def value(g, op):
    if op[0] == 'd' and op != 'dsync' or op == 'frds': return struct.pack('>QQ', double(g), double(g))
    if op[0] == 'f' and not op.startswith(('fsm', 'fscr')) or op in ('cflts', 'cfltu'): return struct.pack('>IIII', *(single(g) for _ in range(4)))
    k = g.random()
    if k < .35: return struct.pack('>IIII', *(g.choice(IE) for _ in range(4)))
    if k < .5: return struct.pack('>8H', *(g.choice(IE) & 0xFFFF for _ in range(8)))
    if k < .6: return bytes(g.choice([0, 1, 127, 128, 255, 0x9F, 0xBF, 0xC0, 0xDF, 0xE0, 31, 16]) for _ in range(16))
    if k < .7: return struct.pack('>I', g.getrandbits(8)) + g.randbytes(12)
    return g.randbytes(16)
def pattern(at): return bytes((x * 167 + (x >> 8) * 59 + 13) & 255 for x in range(at, at + 16))
def work(job):
    seed, cases, items, exe, name = job; g = random.Random(seed); recs, info = [], []
    for index, w in items:
        i = isa.decode(w); clean = pattern(PC); quad = struct.pack('>I', w) + clean[4:]; ls = lambda at: quad if at == PC else pattern(at)
        for _ in range(cases):
            v = [value(g, i.op) for _ in range(4)]
            if g.random() < .2: v[1] = v[0] if g.random() < .5 or i.op[0] != 'f' else bytes(c ^ (128 * g.getrandbits(1) if n % 4 == 0 else 0) for n, c in enumerate(v[0]))
            if i.op in ('fma', 'fms', 'fnms') and g.random() < .3:  # near cancellation: the addend is the product, almost
                x = [model.cut(model.num(p) * model.num(q)) for p, q in zip(model.U(v[0], 4), model.U(v[1], 4))]; v[2] = struct.pack('>IIII', *(y ^ g.choice([0, 1, 0x80000000, 0x80000001]) for y in x))
            r = [struct.pack('>I', n * 0x01030507 & 0xFFFFFFFF) * 4 for n in range(128)]
            for n, x in zip((i.a, i.b, i.c, i.t), v): r[n] = x
            st = dict(r=r, ls=ls, pc=PC, fpscr=g.choice([0, 0, 0x100, 0x200, 0x300, 0x400, 0x800, 0xC00, 0xE00, 0x900])); recs.append(((index, w, i.t, i.a, i.b, i.c, st['fpscr'], 0), tuple(np.void(x) for x in v))); info.append((w, i, st, model.run(i, st)))
    a = np.array(recs, CASE); p, q = T / f'{name}.in', T / f'{name}.out'; a.tofile(p); e = subprocess.run([exe, p, q], capture_output=True, text=True); narrow = 'no AVX-512' in e.stdout
    if e.returncode: raise SystemExit(f'harness: {e.returncode} {e.stdout[-300:]}')
    o = np.fromfile(q, RESULT); p.unlink(); q.unlink(); fails = []; count = collections.Counter(); K = {k: o[k].tolist() for k in RESULT.names if k not in ('t', 'data', 'pad')}
    for n, (w, i, st, m) in enumerate(info):
        count[i.op] += 1
        for way in (1,) if i.op in STEP_ONLY else (0, 1, 2):
            x = 3 * n + way; bad = []; t = o['t'][x].tobytes(); want = m.get('t', st['r'][i.t])
            if 'estimate' in m:
                for lane, v in enumerate(m['estimate']):
                    e = model.U(t, 4)[lane]; src = model.U(st['r'][i.a], 4)[lane]; y = model.num(model.fi(src, e))
                    if v == 0: ok = e & 0x7FFFFFFF == 0x7F800000
                    elif i.op == 'frest': ok = abs(y * v - 1) < Q(1, 1 << 12) or (abs(v) >= Q(2) ** 125 and abs(y) <= Q(2) ** -124)
                    else: ok = abs(y * y * abs(v) - 1) < Q(1, 1 << 12)
                    if not ok: bad.append(f'lane {lane}: {src:08X} -> {e:08X}')
            elif t != want: bad.append(f'{t.hex()} expected {want.hex()}')
            if K['others'][x]: bad.append('another register changed')
            s = m.get('store'); before = struct.pack('>I', w) + pattern(PC)[4:] if s and s[0] == PC else pattern(s[0]) if s else b''
            if s and s[1] != before:
                if K['stored'][x] != 1 or K['at'][x] != s[0] or o['data'][x].tobytes() != s[1]: bad.append(f"stored {K['stored'][x]} at {K['at'][x]:X}, expected {s[0]:X}")
            elif K['stored'][x]: bad.append('unexpected store')
            if K['pc'][x] != m['pc'] and not (way == 1 and m.get('halt')): bad.append(f"goes to {K['pc'][x]:X}, expected {m['pc']:X}")
            if K['fpscr'][x] != m.get('fpscr', st['fpscr']): bad.append('fpscr')
            if bool(K['halt'][x]) != bool(m.get('halt')): bad.append('halt')
            if K['interrupts'][x] != int(m.get('interrupts', False)): bad.append('interrupts')
            c = m.get('channel'); 
            if (K['channel'][x], K['value'][x]) != ((c[0] + 1, c[1]) if c else (0, 0)): bad.append('channel')
            if bad: fails.append((i.op, ('translated', 'interpreted', 'translated for AVX-512')[way], f'{w:08X}', tuple(i)[1:], bad[:2], [st['r'][z].hex() for z in (i.a, i.b, i.c, i.t)]))
    return count, fails, narrow
def main():
    ap = argparse.ArgumentParser(); ap.add_argument('--seed', type=int, default=1); ap.add_argument('--per-form', type=int, default=16); ap.add_argument('--cases', type=int, default=36); ap.add_argument('--mutant', type=int); ap.add_argument('--jobs', type=int, default=min(24, os.cpu_count())); o = ap.parse_args(); t0 = time.time()
    T.mkdir(parents=True, exist_ok=True); tag = 'plain' if o.mutant is None else f'mutant{o.mutant}'; g = random.Random(o.seed); used = words(); made = rare(); pick = []
    for op in sorted(set(used) | set(made)):
        if op in SKIP: continue
        v = used.get(op, []); same = [w for w in v if (lambda i: i.t in (i.a, i.b, i.c))(isa.decode(w))]; pick += g.sample(v, min(o.per_form, len(v))) + g.sample(same, min(4, len(same))) + (made[op] if not v else made[op][:3])
    rows, funcs = [], []
    for n, w in enumerate(pick):
        i = isa.decode(w)
        if i.op in STEP_ONLY: rows.append(f'{{0x{w:08X}, nullptr}}')
        else: funcs.append(f'static void w{n}(Spu& c, u8* ls) {{ (void)c; (void)ls; ' + translate.insn_text(i, '0x1000', lambda r: f'c.r[{r}]') + ' }'); rows.append(f'{{0x{w:08X}, w{n}}}')
    text = '#include <tmx/spu.h>\nusing namespace tmx; struct Word { u32 word; void (*f)(Spu&, u8*); };\n' + '\n'.join(funcs) + '\n#ifndef __AVX512VBMI__\n#define kWordsWide kWords\n#endif\nextern const Word kWordsWide[] = {\n' + ',\n'.join(rows) + f'\n}};\n#ifndef __AVX512VBMI__\nextern const u32 kWordCount = {len(pick)};\n#endif\n'
    # split, one compiler per part
    dirs = T / tag; dirs.mkdir(exist_ok=True); inc = K / 'runtime/include'; step = translate.interpreter()
    if o.mutant is not None:
        import mutate
        h, step = mutate.apply(o.mutant, (inc / 'tmx/spu.h').read_text(encoding='utf8'), step); inc2 = dirs / 'include'; (inc2 / 'tmx').mkdir(parents=True, exist_ok=True); (inc2 / 'tmx/spu.h').write_text(h, encoding='utf8'); (inc2 / 'tmx/ppu.h').write_bytes((inc / 'tmx/ppu.h').read_bytes()); inc = inc2
    (dirs / 'words.cpp').write_text(text, encoding='utf8'); (dirs / 'step.cpp').write_text(step, encoding='utf8'); srcs = [dirs / 'words.cpp', dirs / 'step.cpp', K / 'tests/spu/harness.cpp']
    WIDE = ['-clang:-march=x86-64-v4', '-clang:-mavx512vbmi']; objs = [(s, dirs / (s.stem + '.obj'), []) for s in srcs] + [(srcs[0], dirs / 'wordsw.obj', WIDE)]   # as tools/build_spu.py does it
    ps = [subprocess.Popen([CL, *FLAGS, *more, f'-I{inc}', '-c', s, f'-Fo{x}']) for s, x, more in objs]
    if any([p.wait() for p in ps]): sys.exit('does not compile')
    exe = dirs / 'harness.exe'; subprocess.run([CL, '-nologo', *(x for _, x, _ in objs), f'-Fe{exe}'], check=True, stdout=subprocess.DEVNULL)
    items = list(enumerate(pick)); n = o.jobs
    with cf.ProcessPoolExecutor(n) as ex: res = list(ex.map(work, [(o.seed * 1000 + k, o.cases, items[k::n], exe, f'{tag}{k}') for k in range(n)]))
    count = sum((r[0] for r in res), collections.Counter()); fails = [f for r in res for f in r[1]]; by = collections.Counter((f[0], f[1]) for f in fails); shown = set()
    for f in fails:
        if f[:2] not in shown and len(shown) < 40: shown.add(f[:2]); print('FAIL', by[f[:2]], 'of', count[f[0]], *f)
    print('this processor has no AVX-512: that build was not tested') if any(r[2] for r in res) else None; print(f'{sum(count.values()):,} cases, {len(count)} instructions, {len(fails)} failures in {len({f[0] for f in fails})}, {time.time() - t0:.0f} s; the game uses {len(used)}, without a case: {sorted(set(used) - set(count))}'); sys.exit(bool(fails))
if __name__ == '__main__': main()
