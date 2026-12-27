"""SPU programs to C++: python tools/spu/translate.py [--sizes sizes.json] [--natives natives.txt] [--repairs repairs.txt] [--programs N] exe/game/spu exe/system/spu generated/spu        (images from tools/scan/spu_programs.py and spu_library.py)

A function is a set of blocks joined by jumps and by falling through; a jump to the start of a known function is a tail call. Each function can be
entered at its start, behind every call and at every address that code or data mentions. A computed jump goes through the program's table;
what the table does not know is interpreted by spu_run, so an address nobody foresaw costs time but not correctness.

Every function exists twice. The plain version (class Function) is made of the exact instructions of spu.h, registers are local variables, written back to c.r where somebody else
may look: at calls, returns, stops. The quick version (class Quick) stands in the table. It knows more about the values (facts.py) and counts on single precision numbers of a
usual size, so that one host instruction does what the SPU's does, which has no infinity, no NaN and no -0. What it counts on is looked at once (look) and tested before anything
leaves the registers (commit): before a store, a channel, a call, a jump. When the test fails, the registers as they were at the first look are written back and the plain version goes on
from there; it hands over to the quick one again at the next loop head. sizes.json (sizes.py) says what size is usual where; it is about speed only.
In job programs, registers that nobody reads after a return are not written back (Program.needs, SpuProgram::kept)."""
import collections, concurrent.futures, functools, hashlib, json, os, struct, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent)); from isa import *; import facts; from natives import natives, pieces, repairs
NAMES = {'and': 'and_', 'or': 'or_', 'xor': 'xor_', 'a': 'aw', 'nop': 'nothing', 'lnop': 'nothing', 'hbr': 'nothing', 'hbra': 'nothing', 'hbrr': 'nothing', 'dsync': 'sync'}
HALT = {'heq': 'b', 'hgt': 'b', 'hlgt': 'b', 'heqi': 'i', 'hgti': 'i', 'hlgti': 'i'}
IND = {'bi', 'biz', 'binz', 'bihz', 'bihnz'}; COND = {'brz': '!spu::w0(%s)', 'brnz': 'spu::w0(%s)', 'brhz': '!(spu::w0(%s) & 0xFFFF)', 'brhnz': '(spu::w0(%s) & 0xFFFF)'}; PLAIN = {'biz': 'brz', 'binz': 'brnz', 'bihz': 'brhz', 'bihnz': 'brhnz'}
UNKNOWN = {'mfspr', 'mtspr', 'bisled'}      # no program uses them; bisled needs an event model
# Loops with a native version: (image, its sha1, address of the loop's head) -> (function pointer, registers it changes, registers it only reads), from the game's list (natives.txt, read by natives.py). It does as many
# rounds as it likes, also none, and leaves the registers as they are at the head after them; the translated loop goes on from there. Without the runtime the pointer is null. Only the quick version asks.
def read_natives():
    f = os.environ.get('TMX_NATIVES')
    if not f: return {}
    return natives(f)
HOOKS = read_natives()
# Mistakes of the game in its SPU programs: (image, its sha1, address) -> (the instruction there, the one that takes its place), from the game's list (repairs). The runtime changes the same words in the image in memory
def read_repairs(): f = os.environ.get('TMX_REPAIRS'); return repairs(f) if f else {}
REPAIRS = read_repairs()
# Whole functions with a native version: (image, its sha1, address) -> function pointer. It gets the registers in c.r, does all that the function does and returns where that goes on, or 0 if it did nothing.
# SKIPS, pieces inside a function: (image, its sha1, address of a block) -> (function pointer, block where the program goes on, registers that are read there and set in between, registers the piece reads).
# A piece gets c, ls, the read ones and references for the set ones; false: it did nothing, it runs translated. Registers in between that nobody reads afterwards by the rules of the SPU's C keep what they had. Only the quick version asks.
# JUMPS: functions that may also name another place of the same program: it goes on there, with the same way back. ALSO: places where a native version goes on, so they must be enterable
def read_pieces(): f = os.environ.get('TMX_NATIVES'); return pieces(f) if f else ({}, {}, set(), set(), set())
FUNCTIONS, SKIPS, JUMPS, ALSO, CLOSELY = read_pieces()
ENDS = {'br', 'bra', 'bi', 'iret', 'stop', 'stopd'}
EFFECT = {'stqd', 'stqx', 'stqa', 'stqr', 'rdch', 'wrch', 'rchcnt', 'brsl', 'brasl', 'bisl'}
# What an instruction function in spu.h takes: a, b, k (the third register), t (the old value of the target), i (the constant), d (FPSCR). All of them return the new value of t
SIG = {}
for sig, ops in {'ab': 'shlqby shlqbybi rotqby rotqbybi rotqmby rotqmbybi shlqbi rotqbi rotqmbi cbx chx cwx cdx ah a sfh sf cg bg mpy mpyu mpyh mpys mpyhh mpyhhu avgb absdb sumb and andc or orc xor nand nor eqv shl rotm rotma rot shlh rothm rotmah roth '
                       'ceqb ceqh ceq cgtb cgth cgt clgtb clgth clgt fa fs fm fceq fcmeq fcgt fcmgt fi',
                 'ai': 'shlqbyi rotqbyi rotqmbyi shlqbii rotqbii rotqmbii cbd chd cwd cdd ahi ai sfhi sfi mpyi mpyui andbi andhi andi orbi orhi ori xorbi xorhi xori shli rotmi rotmai roti shlhi rothmi rotmahi rothi ceqbi ceqhi ceqi cgtbi cgthi cgti clgtbi clgthi clgti csflt cuflt cflts cfltu',
                 'a': 'fsmb fsmh fsm gb gbh gbb clz cntb xsbh xshw xswd orx frest frsqest', 'i': 'il ilh ilhu ila fsmbi', 'ti': 'iohl', 'abt': 'addx sfx cgx bgx mpyhha mpyhhau', 'abk': 'mpya selb shufb fma fms fnms',
                 'abd': 'dfa dfs dfm', 'abtd': 'dfma dfms dfnms dfnma', 'ad': 'fesd frds'}.items():
    for op in ops.split(): SIG[op] = sig
USES = {'lqd': 'a', 'lqx': 'ab', 'stqd': 'ta', 'stqx': 'tab', 'stqa': 't', 'stqr': 't', 'wrch': 't', 'fscrwr': 'a', 'heq': 'ab', 'hgt': 'ab', 'hlgt': 'ab', 'heqi': 'a', 'hgti': 'a', 'hlgti': 'a', 'brz': 't', 'brnz': 't', 'brhz': 't', 'brhnz': 't',
        'bi': 'a', 'bisl': 'a', 'biz': 'ta', 'binz': 'ta', 'bihz': 'ta', 'bihnz': 'ta'}   # the others read what SIG says
SETS = set(SIG) | {'link', 'lqd', 'lqx', 'lqa', 'lqr', 'rdch', 'rchcnt', 'fscrrd', 'brsl', 'brasl', 'bisl'}
def uses(i):
    m = 0
    for x in USES.get(i.op) or SIG.get(i.op, ''): m |= {'a': 1 << i.a, 'b': 1 << i.b, 'k': 1 << i.c, 't': 1 << i.t}.get(x, 0)
    return m
def text(op, t, a, b, k, i, pc, ns='spu::'):
    """One instruction as C++: t, a, b, k name registers, i is the constant, or the channel. The interpreter and the translated code are both made of this."""
    f = ns + NAMES.get(op, op)
    if op in SIG: return f"{t} = {f}({', '.join({'a': a, 'b': b, 'k': k, 't': t, 'i': str(i), 'd': 'c.fpscr'}[x] for x in SIG[op])});"
    if op in ('lqa', 'lqr', 'stqa', 'stqr'): at = f'{i} * 4' if op[-1] == 'a' else f'{pc} + {i} * 4'; return f'{t} = {ns}lqa(ls, {at});' if op[0] == 'l' else f'{ns}stqa(ls, {t}, {at});'
    if op == 'wrch': return f'{f}(c, ls, {pc}, {a}, {t});'
    return {'lqd': f'{t} = {f}(ls, {a}, {i});', 'lqx': f'{t} = {f}(ls, {a}, {b});', 'stqd': f'{f}(ls, {t}, {a}, {i});', 'stqx': f'{f}(ls, {t}, {a}, {b});', 'rdch': f'{t} = {f}(c, ls, {pc}, {a});', 'rchcnt': f'{t} = {f}(c, ls, {pc}, {a});',
            'fscrrd': f'{t} = {f}(c.fpscr);', 'fscrwr': f'{f}(c, {a});', 'sync': 'SPU_SYNC(ls);', 'dsync': 'SPU_SYNC(ls);'}.get(op, '')
def insn_text(i, pc, name): return text(i.op, name(i.t), i.a if i.op in ('rdch', 'rchcnt', 'wrch') else name(i.a), name(i.b), name(i.c), i.i, pc)
ALL = (1 << 128) - 1
def regs(m):
    while m: n = (m & -m).bit_length() - 1; yield n; m &= m - 1

def read_sizes():
    f = os.environ.get('TMX_SIZES')
    if f and not Path(f).exists(): sys.exit(f'{f} is not there, but TMX_SIZES or --sizes names it')
    return json.load(open(f)) if f else {}
KNOWN = read_sizes()   # how large the floats of the game are (sizes.py): `limits` by instruction and register, `rare` where the exact form is better. It is about speed only; without the list everything is right as well
class Program:
    def __init__(s, index, p, d):
        s.p = p; s.name = f"p{index:02}"; s.rare = {int(x, 16) for x in KNOWN.get(s.name, {}).get('rare', ())}; s.limits = KNOWN.get(s.name, {}).get('limits', {}); s.kind = {'elf': 0, 'module': 0, 'job': 1, 'policy': 2}[p['kind']]; s.mem = {}; data = []; b = (d / p['image']).read_bytes(); s.hooks = {}
        for (image, sha, a), h in HOOKS.items():
            if image == p['image']:
                if hashlib.sha1(b).hexdigest() != sha: sys.exit(f'{image} is not the one that the native loop {h[0]} was written for')
                s.hooks[a] = h
        s.skips = {a: h for (image, sha, a), h in SKIPS.items() if image == p['image'] and hashlib.sha1(b).hexdigest() == sha}
        s.closely = hashlib.sha1(b).hexdigest() in CLOSELY and os.environ.get('TMX_SPU_CLOSELY') != '0'
        s.whole = {a: h for (image, sha, a), h in FUNCTIONS.items() if image == p['image'] and hashlib.sha1(b).hexdigest() == sha}
        if s.kind == 0:
            sh = section_ranges(b) if p['kind'] == 'elf' else None; s.entry = p['entry']; s.pic = p['anywhere'] if 'anywhere' in p else p['kind'] == 'module' and p['loads'][0]['at'] < 0x200 and struct.unpack_from('>I', b, 24)[0] < 0x2000      # a module linked for the very beginning is a piece that other SPU code loads wherever it has room; with much empty memory (+18) it is a whole program for an SPU of its own. Where the index says it (anywhere), that counts
            for l in p['loads']:
                x = b[l['file']:l['file'] + l['bytes']]; data.append((l['at'], x))
                for k in range(0, len(x) & ~3, 4):
                    at = l['at'] + k
                    if any(lo <= at < hi for lo, hi in sh) if sh else l['code']: s.mem[at] = struct.unpack_from('>I', x, k)[0]
        else:
            base = 0xA00 if s.kind == 2 else 0; end = p['header'][1] if s.kind == 1 else len(b); s.entry = base; s.pic = s.kind == 1; data.append((base, b))
            for k in range(0, end & ~3, 4): s.mem[base + k] = struct.unpack_from('>I', b, k)[0]
        s.repairs = []
        for (image, sha, a), (old, new) in REPAIRS.items():
            if image != p['image']: continue
            if hashlib.sha1(b).hexdigest() != sha: sys.exit(f'{image} is not the one that the repair at {a:X} was written for')
            if s.mem.get(a) != old: sys.exit(f'{image}: at {a:X} stands {f"{s.mem[a]:08X}" if a in s.mem else "no code"}, not {old:08X}')
            s.mem[a] = new; s.repairs.append((next((l['file'] + a - l['at'] for l in p.get('loads', []) if l['at'] <= a < l['at'] + l['bytes']), a - (0xA00 if s.kind == 2 else 0)), old, new))
        s.ins = {a: decode(w) for a, w in s.mem.items()}; s.lo, s.hi = min(s.mem), max(s.mem) + 4; s.data = data
        s.code = set(); s.heads = set(); s.calls = {s.entry}; s.enter = {s.entry}
        for a in p.get('entries', ()):
            if a in s.ins: s.calls.add(a); s.enter.add(a); s.follow(a)
        s.follow(s.entry); s.discover()
        for a in s.whole:
            if a not in s.code: sys.exit(f"{p['image']} has no function at {a:X}")
            s.calls.add(a); s.enter.add(a); s.heads.add(a)   # a function that has a native version is never built into another
        for image, sha, a in ALSO:
            if image == p['image'] and hashlib.sha1(b).hexdigest() == sha:
                if a in s.ins and a not in s.code: s.follow(a); s.discover()      # nobody was seen going there: that is why it was named
                s.enter.add(a); s.heads.add(a)

    def sound(s, start):  # follows a guess without keeping it: real code never runs into something undecodable
        seen = set(); todo = [start]
        while todo:
            pc = todo.pop()
            while pc not in seen and pc not in s.code:
                i = s.ins.get(pc)
                if i is None or i.op in UNKNOWN or s.mem[pc] == 0: return False
                seen.add(pc)
                if i.op in BRANCH:
                    t = target(pc, i)
                    if t not in s.ins: return False
                    todo.append(t)
                if i.op in ENDS: break
                pc += 4
        return True
    def follow(s, start):
        todo = [start]; s.heads.add(start)
        while todo:
            pc = todo.pop()
            while pc not in s.code:
                i = s.ins.get(pc)
                if i is None: break
                s.code.add(pc)
                if i.op in BRANCH:
                    t = target(pc, i)
                    if i.op in ('brsl', 'brasl') and t != pc + 4 and t in s.ins: s.calls.add(t); s.enter.add(t)
                    if t in s.ins: s.heads.add(t); todo.append(t)
                if i.op in ('brsl', 'brasl', 'bisl', 'stop', 'stopd', 'wrch') and pc + 4 in s.ins:
                    if i.op != 'wrch' and not (i.op in BRANCH and target(pc, i) == pc + 4): s.enter.add(pc + 4); s.heads.add(pc + 4)
                    if i.op == 'stop': todo.append(pc + 4)
                if i.op in ENDS: break
                pc += 4
    def guess(s, a, call=False):
        if a in s.ins and not a & 3 and (a in s.code or s.sound(a)):
            s.enter.add(a); s.heads.add(a); call and s.calls.add(a); s.follow(a); return True
    def discover(s):
        if not s.pic or s.kind == 0:  # absolute addresses: in data and in constants
            for at, x in s.data:
                for k in range(0, len(x) & ~3, 4):
                    if at + k in s.code: continue
                    w = struct.unpack_from('>I', x, k)[0]; s.guess(w)
                    if w >> 23 == 0x60: s.guess(w >> 7 << 2 & 0x3FFFC)   # `bra`: what a program puts at address 0 to take interrupts
        while True:
            n = len(s.code), len(s.enter)
            for a in sorted(s.code):
                i = s.ins[a]
                if i.op == 'ila' and (not s.pic or s.kind == 0): s.guess(i.i)
                if i.op in IND or i.op == 'bisl':  # "branch to the next but one", used to switch interrupts
                    s.guess(a + 4)
            # what stands behind the end of a block and was not reached yet: jump table targets and functions called through pointers
            for a in sorted(s.code):
                if s.ins[a].op in ENDS or a + 4 not in s.code:
                    b = a + 4
                    while b in s.ins and b not in s.code and (s.mem[b] == 0 or s.ins[b] and s.ins[b].op in ('nop', 'lnop')): b += 4
                    if b in s.ins and b not in s.code: s.guess(b)
            if n == (len(s.code), len(s.enter)): break
        for a in s.code:   # where computed jumps between instructions of a run lead: after every ending the next word is known now
            if s.ins[a].op in IND and a + 4 in s.code: s.heads.add(a + 4)

    def functions(s):
        up = {a: a for a in s.code}
        def find(a):
            while up[a] != a: up[a] = up[up[a]]; a = up[a]
            return a
        def join(a, b): up[find(b)] = find(a)
        for a in s.code:
            i = s.ins[a]
            if i.op in BRANCH and i.op not in ('brsl', 'brasl'):
                t = target(a, i)
                if t in s.code and t not in s.calls: join(a, t)
            if i.op not in ENDS or i.op == 'stop':
                if a + 4 in s.code and a + 4 not in s.calls: join(a, a + 4)
            for t in s.two.get(a, ((),))[0]:
                if t in s.code and t not in s.calls: join(a, t)
        f = collections.defaultdict(list)
        for a in sorted(s.code): f[find(a)].append(a)
        return sorted(f.values())

    def build_in(s):
        """Small functions that call nobody are built into their callers, in the sound engine's programs: a copy at an address of its own above 0x40000 for every call, with a jump to it in place of the call and one
        back in place of the return. Everything below then sees one function, and no register goes through c.r. s.site: the call that a copy belongs to. The function itself stays, for everybody else."""
        if not s.closely or os.environ.get('TMX_SPU_BUILD_IN') == '0': return
        most = int(os.environ.get('TMX_SPU_BUILD_IN', 48)); k = 0
        for again in range(int(os.environ.get('TMX_SPU_BUILD_ROUNDS', 2))):   # a function whose calls are all built in calls nobody any more
            small = {}; sites = collections.defaultdict(list); links = collections.defaultdict(set)
            for a in s.code:
                i = s.ins[a]
                if i.op in ('brsl', 'brasl') and target(a, i) != a + 4: sites[target(a, i)].append(a); links[target(a, i)].add(i.t)
            for t in sites:
                todo = [t]; f = set(); good = t in s.code and t not in s.whole and links[t] == {0}
                while todo and good:
                    a = todo.pop()
                    if a in f: continue
                    f.add(a); i = s.ins.get(a); op = i.op if i else ''; good = a in s.code and len(f) <= most and op not in UNKNOWN and op not in HALT and op not in ('', 'rdch', 'wrch', 'rchcnt', 'stop', 'stopd', 'sync', 'dsync', 'fscrwr', 'iret', 'bisl', 'brsl', 'brasl') and a not in s.hooks and (a == t or a not in s.calls)
                    if not good: break
                    if op in IND: good = i.a == 0 and not s.mem[a] >> 14 & 0x30
                    elif i.t == 0 and op in SETS: good = a >> 20 or op == 'lqd' and i.a == 1   # it must not touch the way back, but may lay it by and fetch it again
                    elif op in BRANCH: x = target(a, i); good = s.pos(x) > s.pos(a); todo.append(x)       # no loops: they may wait for somebody
                    if op not in ENDS: todo.append(a + 4)
                if good and t - 4 not in f: small[t] = sorted(f)
            if again: small = {t: f for t, f in small.items() if any(a >> 20 for a in f)}
            for t, f in sorted(small.items()):
                for a in sorted(sites[t]):
                    back = a + 4
                    if back not in s.ins or a in s.code and s.ins[a].op not in ('brsl', 'brasl'): continue
                    up = {}
                    for r in sorted({x >> 20 for x in f}): k += 1; up[r] = k << 20
                    for r in up: s.site[up[r]] = up[0] | s.site[r << 20] & 0x3FFFF if r and not s.site[r << 20] >> 20 else up[s.site[r << 20] >> 20] | s.site[r << 20] & 0x3FFFF if r else a
                    new = lambda x: up[x >> 20] | x & 0x3FFFF
                    exit = up[0] | max(x for x in f if x < 0x40000) + 16
                    def put(at, i, like): s.ins[at] = i; s.mem[at] = s.mem[like] & ~(0x30 << 14); s.code.add(at)
                    for x in f:
                        i = s.ins[x]
                        if i.op == 'bi': i = Insn('bra', 0, 0, 0, 0, back >> 2 if back >> 20 == 0 else back >> 2)
                        elif i.op in IND: assert not x >> 20; i = Insn(PLAIN[i.op], i.t, 0, 0, 0, (exit & 0x3FFFF) - x >> 2); put(exit, Insn('bra', 0, 0, 0, 0, back >> 2), x)
                        elif i.op in ('br', 'bra'): i = Insn('bra', 0, 0, 0, 0, new(target(x, i)) >> 2)
                        put(new(x), i, x)
                        if x in s.rare: s.rare.add(new(x))
                        for r in range(129):
                            if (v := s.limits.get(f'{x:X}:{r}')) is not None: s.limits[f'{new(x):X}:{r}'] = v
                    put(up[0] | t - 4, Insn('link', 0, 0, 0, 0, back & 0x3FFFF), t); s.ins[a] = Insn('bra', 0, 0, 0, 0, (up[0] | t - 4) >> 2)
                    if back not in s.calls: s.enter.discard(back)
    def pos(s, a): return (*s.pos(s.site[a >> 20 << 20]), a) if a >> 20 else (a,)     # where an address stands in the function: a copy stands where it is called
    def emit(s):
        s.site = {}; s.build_in(); s.two = {}; funcs = s.functions(); s.owner = {}; out = []; slow = []
        for f in funcs:
            for a in f: s.owner[a] = f[0]
        if s.closely and os.environ.get('TMX_SPU_JOIN') != '0':   # a loop through a register that leads into another piece: one function
            s.table = {a: s.owner[a] for a in s.enter if a in s.code and a < 0x40000}; s.links(funcs); s.ways(funcs); funcs = s.functions(); s.owner = {a: f[0] for f in funcs for a in f}
        s.enter = {a for a in s.enter if a in s.code and a < 0x40000} | {f[0] for f in funcs}; s.table = {a: s.owner[a] for a in s.enter}; s.count = len(s.code); s.nfuncs = len(funcs)
        s.back = {a + 4 for a in s.code if s.ins[a].op in ('brsl', 'brasl', 'bisl')} - s.calls - {f[0] for f in funcs}
        s.image(); s.links(funcs); s.ways(funcs); F = [Function(s, f) for f in funcs]; s.f = {x.me: x for x in F}
        s.keeps(F); s.needs(F)
        while any([x.flow() for x in F]): pass                      # what callees read and write feeds back into their callers
        for x in F:
            q = Quick(x); out.append((len(x.f), q.text()))
            if q.resume is not None: slow.append((len(x.f), x.text(q.resume, q.heads)))
        for a, h in [*s.hooks.items(), *s.skips.items()]:
            if sum(t.count(f'if ({h[0]})') for _, t in out) != 1: sys.exit(f'{s.name}: the native loop {h[0]} at {a:X} is not in the code once')
        s.code = {a for a in s.code if a < 0x40000}; s.mem = {a: w for a, w in s.mem.items() if a < 0x40000}
        return out, slow
    moves = property(lambda s: s.__dict__.setdefault('_moves', {}))
    def limit(s, a, r):  # what a float operand is taken to be below, as a power of two
        x = s.limits.get(f'{a:X}:{r}'); return x if x is not None else SMALL if s.ins[a].op in SUM or s.ins[a].op == 'fi' else FINITE
    def big(s, a):
        """Is the result looked at instead of the operands? Where they may be so large that the result could be too: a host result below 2^127 is right whatever the operands were.
        A number with the exponent 255, which the host takes for infinite or none at all, leaves a result that is no smaller than that. 128: the result, as a register of sizes.json"""
        i = s.ins[a]
        if i.op not in SUM or a in s.rare or s.limits.get(f'{a:X}:128', 127) > 127: return 0
        e = [s.limit(a, {'a': i.a, 'b': i.b, 'k': i.c}[x]) for x in SUM[i.op]]
        return s.limits.get(f'{a:X}:128', 127) if (max(e) + 1 if i.op in ('fa', 'fs') else e[0] + e[1] if i.op == 'fm' else max(e[0] + e[1], e[2]) + 1) > FINITE else 0
    def needs(s, F):
        """Which registers matter when a function returns: s.kept[f]. Only in job programs, whose functions are called from known places, by the job module at the entry, or through a
        pointer from inside. Everything else may be continued by code that is not known here, there all registers matter."""
        s.kept = {x.me: ALL for x in F}; s.M = {}
        if s.kind != 1 and not s.closely: return
        lib = s.closely; ARGS = s.args = globals()['ARGS']
        kept = {}; led = {t for x in F for b in x.blocks for t in x.next[b[0]]}; inner = sorted(s.enter - s.back - s.calls - {x.me for x in F} - led)   # entries that no jump or block is seen to lead to
        words = {s.ins[a].i & 0x3FFFF for a in s.code if s.ins[a].op in ('ila', 'il', 'iohl')} | {w for at, x in s.data for (w,) in struct.iter_unpack('>I', x[:len(x) & ~3])}; direct = {s.owner[target(a, s.ins[a])] for x in F for a in x.f if x.calls(a) and s.ins[a].op != 'bisl' and target(a, s.ins[a]) in s.table}
        taken = {x.me for x in F if x.me in words or x.me not in direct}   # functions a pointer may lead to: their address stands somewhere, or nobody calls them
        named = {x.me for x in F if x.me in words}         # a function whose address stands somewhere may be what a pointer calls; goes: where a jump through a register leads, if the constant is seen in its block
        if lib:                                                       # an `ila` that only makes the head of a loop for a `bi` that is understood (ways) is no pointer
            pure = {w for at, x in s.data for (w,) in struct.iter_unpack('>I', x[:len(x) & ~3])} | {s.ins[a].i & 0x3FFFF for a in s.code if s.ins[a].op in ('il', 'iohl')}; led_to = {t for ts, _ in s.two.values() for t in ts}
            named = {m for m in named if m in pure or m not in led_to}
        for x in F if lib else ():
            for b in x.blocks:
                a = b[-1]; i = s.ins[a]
                if i.op != 'bi' or i.a in s.link[x.me] or a in s.two or a in s.goes: continue
                for y in reversed(b[:-1]):
                    j = s.ins[y]
                    if x.calls(y) and x.callee(y)[1] >> i.a & 1: break
                    if j.op in SETS and j.t == i.a:
                        if j.op == 'ila' and j.i in s.table: s.goes[a] = j.i
                        break
        def run_of(a):
            m = 0
            while a + 4 in s.code: 
                a += 4; m |= uses(s.ins[a])
                if s.ins[a].op in ENDS or s.ins[a].op in IND: break
            return m
        def run(first):  # first: only what functions read themselves (at); then with what is read after they return, too
            at = {x.me: dict.fromkeys(x.start, 0) for x in F}; more = True; through = 0
            def reach(t, at=at): return at[s.owner[t]].get(t, ALL) if t in s.table else ALL
            def passes(x, t):  # the function at t returns to our callers
                nonlocal more
                if t in s.table and kept[x.me] & ~kept[s.owner[t]]: kept[s.owner[t]] |= kept[x.me]; more = True
            for x in F: kept[x.me] = KEPT if not first and x.me == s.owner[s.entry] else 0
            while more:
                more = False
                for x in F:
                    N = at[x.me]
                    for b in reversed(x.blocks):
                        v = 0; a = b[-1]
                        for t in x.next[b[0]]: v |= N[t]
                        if s.ins[a].op not in ENDS and a + 4 not in x.inside: v |= reach(a + 4); passes(x, a + 4); s.M[~a] = v
                        for a in reversed(b):
                            i = s.ins[a]
                            if x.calls(a):
                                own_reads = 0
                                if i.op == 'bisl': through |= v; v |= KEPT | s.args; own_reads = 0 if lib else ALL
                                else:
                                    t = target(a, i)
                                    if t in s.table and v & ~kept[s.owner[t]] and not first: kept[s.owner[t]] |= v; more = True
                                    own_reads = reach(t) if first else reach(t, own); v |= own_reads & (ALL if lib else KEPT | s.args)   # lib: whatever it reads, hand-written loops store such rubbish in their first round. Otherwise: arguments beyond those were set after the call that left rubbish in them
                                s.M[a] = v | own_reads; v = v & ~(1 << i.t) | uses(i); continue
                            if i.op in SETS: v &= ~(1 << i.t)
                            v |= uses(i)
                            if i.op in IND:
                                if a in s.two:
                                    m = kept[x.me] if s.two[a][1] else 0
                                    for t in s.two[a][0]:
                                        if t not in x.inside: m |= reach(t); passes(x, t)
                                    s.M[a] = m; v |= m; continue
                                v |= kept[x.me]
                                if a in s.goes: v |= reach(s.goes[a]); passes(x, s.goes[a]); s.M[a] = v
                                elif i.a not in s.link[x.me]:         # a switch, or the last call of a function through a pointer
                                    if lib:
                                        for t in taken: v |= reach(t); passes(x, t)
                                    v |= KEPT | s.args | run_of(a)     # to the start of a block, or into the run of instructions that follows
                                    for t in x.start: v |= N[t]
                                    for t in inner: v |= reach(t); passes(x, t)
                                    s.M[a] = v if lib else ALL
                                else: s.M[a] = v
                            elif i.op in HALT or i.op in ('stop', 'stopd'): v |= KEPT | (reach(a + 4) if i.op in ENDS and a + 4 in s.code else 0); s.M[a] = v   # the kernel looks at no other register
                            elif i.op in UNKNOWN or i.op in ENDS and i.op not in ('br', 'bra'): v = ALL
                            elif (i.op in ('br', 'bra') or i.op in COND) and target(a, i) not in x.inside: v |= reach(target(a, i)); passes(x, target(a, i)); s.M[a] = v
                        if v & ~N[b[0]]: N[b[0]] |= v; more = True
                    if x.me in taken and through & ~kept[x.me] and not first: kept[x.me] |= through; more = True
            return at
        own = run(True)
        while lib:                                                    # what pointers may be handed: until nothing is added
            m = s.args
            for f in named: s.args |= own[f].get(f, 0) & (1 << 80) - 1
            if m == s.args: break
            own = run(True)
        run(False); s.kept = dict(kept); s.own = own
    def keeps(s, F):
        """Which registers a function gives back as it got them: s.same[f]. Followed instruction by instruction: r1 as so far from where it was, r80 to r127 as still the caller's, laid by on the stack, or fetched
        back from the very place. That nothing else writes into those places is the rule of every compiler, and tests/spu/replay looks after every call whether it was so (TMX_REPLAY_KEEPS). Only in the sound
        engine's programs; elsewhere nothing is taken for granted."""
        s.same = {x.me: 0 for x in F}; s.fetched = set()
        if not s.closely: return
        s.same = {x.me: STAYS for x in F}; more = True
        while more:
            more = False; s.fetched = set()
            for x in F:
                led = {t for b in x.blocks for t in x.next[b[0]]}; loose = [t for t in x.start if t in s.enter and t not in led and t != x.me and t not in s.back]      # reached by a switch only
                I = {x.me: (0, STAYS, frozenset())}; todo = [x.me]; good = STAYS          # how far r1 is from its first place (None: unknown), whose variable holds the caller's value, (register, place) laid by
                for t in x.start:
                    if t in s.calls and t != x.me: I[t] = (0, STAYS, frozenset()); todo.append(t)
                def to(t, st):
                    old = I.get(t); new = st if old is None else (old[0] if old[0] == st[0] else None, old[1] & st[1], old[2] & st[2])
                    if new != old: I[t] = new; t in todo or todo.append(t)
                while todo:
                    b = x.start[todo.pop()]; sp, own, laid = I[b[0]]; laid = set(laid)
                    for a in b:
                        i = s.ins[a]
                        if x.calls(a):
                            t = s.owner.get(target(a, i)) if i.op != 'bisl' else None; keep = s.same[t] if t is not None and target(a, i) in s.table else STAYS; own &= keep | ~STAYS
                            if not keep >> 1 & 1: sp = None
                            own &= ~(1 << i.t); continue
                        if i.op == 'stqd' and i.a == 1 and sp is not None:
                            k = sp + 16 * i.i; laid = {y for y in laid if y[1] != k}
                            if (own >> i.t & 1 and i.t >= 80) or (i.t == 1 and sp == 0): laid.add((i.t, k))
                        elif i.op == 'lqd' and i.a == 1 and sp is not None and (i.t, sp + 16 * i.i) in laid:
                            s.fetched.add(a)
                            if i.t == 1: sp = 0
                            own |= 1 << i.t
                        elif i.op in SETS:
                            if i.t == 1: sp = sp + i.i if i.op == 'ai' and i.a == 1 and sp is not None else None; own = own | 2 if sp == 0 else own & ~2
                            else: own &= ~(1 << i.t)
                        if i.op in IND:
                            if a in s.two:
                                if s.two[a][1]: good &= own
                                for t in s.two[a][0]:
                                    if t not in x.inside: good &= own & s.same[s.owner[t]]
                                continue
                            if i.a in s.link[x.me] or sp == 0: good &= own
                            if i.a not in s.link[x.me]:
                                for t in loose: to(t, (sp, own, frozenset(laid)))
                        elif i.op in ('br', 'bra') or i.op in COND:
                            t = target(a, i)
                            if t not in x.inside: good &= own & (s.same[s.owner[t]] if t in s.table else 0)
                    if s.ins[b[-1]].op not in ENDS and b[-1] + 4 not in x.inside: good &= own & (s.same[s.owner[b[-1] + 4]] if b[-1] + 4 in s.table else 0)
                    for t in x.next[b[0]]: to(t, (sp, own, frozenset(laid)))
                if any(t not in I for t in x.start): good = 0                # a block nobody knows the way to
                if good != s.same[x.me]: s.same[x.me] = good; more = True
    def matter(s, a): return s.M.get(a, ALL)   # the registers that count when the function is left at a, ~a: by running past it
    def image(s):  # quadwords that `lqr` and `lqa` read and no instruction of the program is seen to write
        s.quads = {}; wrote = {(4 * s.ins[a].i + (a if s.ins[a].op == 'stqr' else 0)) & 0x3FFF0 for a in s.code if s.ins[a].op in ('stqr', 'stqa')}
        for a in s.code:
            if s.ins[a].op in ('lqr', 'lqa') and a not in s.rare:
                q = (4 * s.ins[a].i + (a if s.ins[a].op == 'lqr' else 0)) & 0x3FFF0
                if q in wrote or s.pic and s.ins[a].op == 'lqa': continue
                for at, x in s.data:
                    if at <= q and q + 16 <= at + len(x): s.quads[a] = int.from_bytes(x[q - at:q - at + 16], 'big')
    def links(s, funcs):  # which registers hold the way back in a function: what its callers put the address in
        s.link = {f[0]: {0} for f in funcs}; tails = collections.defaultdict(set)
        for a in s.code:
            i = s.ins[a]; me = s.owner[a]
            if i.op in ('brsl', 'brasl') and target(a, i) in s.owner and target(a, i) != a + 4: s.link[s.owner[target(a, i)]].add(i.t)
            elif i.op in BRANCH and s.owner.get(target(a, i), me) != me: tails[me].add(s.owner[target(a, i)])
            if i.op not in ENDS and s.owner.get(a + 4, me) != me: tails[me].add(s.owner[a + 4])
        while True:
            n = sum(map(len, s.link.values()))
            for me, to in tails.items():
                for x in to: s.link[x] |= s.link[me]
            if n == sum(map(len, s.link.values())): break
    def ways(s, funcs):
        """Loops written by hand end in `bi` through a register that holds either the loop's head or the way back, chosen by `selb`. s.two[a] = (heads and other places, may it be the way back) where every value the
        register can have is seen: followed through the function from `ila`, moves and `selb`. Only in the sound engine's programs, and only for a `bi` that does not touch the interrupts."""
        s.two = {}; s.goes = {}
        if not s.closely: return
        W = {at + k: w for at, x in s.data for k, (w,) in enumerate(struct.iter_unpack('>I', x[:len(x) & ~3])) for k in (4 * k,)}
        called = {target(a, s.ins[a]) for a in s.code if s.ins[a].op in ('brsl', 'brasl') and target(a, s.ins[a]) != a + 4} | {s.entry} | set(s.whole)
        jumps = [a for a in s.code if s.ins[a].op == 'bi' and not s.mem[a] >> 14 & 0x30 and s.ins[a].a not in s.link[s.owner[a]]]; led = set()
        tables = {}
        def follow(starts):
            I = {}; todo = []                                         # address -> register -> what it may hold; a register that is not in it may hold anything
            for f in starts: I[f] = {r: frozenset(['back']) for r in s.link[s.owner[f]]}; todo.append(f)
            def to(t, st):
                if t not in s.code or t in called: return              # whoever goes on at a function that others call has put the way back where it belongs
                old = I.get(t); new = dict(st) if old is None else {r: old[r] | st[r] for r in old if r in st}
                if new != old: I[t] = new; todo.append(t)
            while todo:
                a = todo.pop(); st = dict(I[a]); i = s.ins[a]; op = i.op; call = op in ('brsl', 'brasl', 'bisl') and not (op != 'bisl' and target(a, i) == a + 4)
                if call: st = {r: x for r, x in st.items() if r >= 80 and r != i.t}
                elif op in ('brsl', 'brasl'): st[i.t] = frozenset([a + 4])
                elif op == 'ai' and i.i and len(st.get(i.a, 'ab')) == 1 and type(min(st[i.a])) is int and i.t == i.a and i.i == 8: st[i.t] = frozenset(x + i.i & 0x3FFFF for x in st[i.a])
                elif op == 'ila': st[i.t] = frozenset([i.i])
                elif op in ('ori', 'ai') and not i.i or op == 'or' and i.a == i.b: st.pop(i.t, None) if i.a not in st else st.__setitem__(i.t, st[i.a])
                elif op == 'selb': x = st[i.a] | st[i.b] if i.a in st and i.b in st else None; st.pop(i.t, None) if x is None or len(x) > 8 else st.__setitem__(i.t, x)
                elif op in SETS: st.pop(i.t, None)
                if op == 'bi':
                    for t in st.get(i.a, tables.get(a, ((),))[0]):
                        if t != 'back': to(t, st)
                    continue
                if op in BRANCH and not call: to(target(a, i), st)
                if op not in ENDS: to(a + 4, st)
            return I
        # which functions are entered with nothing known but the way back: called ones, and those whose address is more than the head of such a loop. The others are entered from where their labels are made
        starts = {f[0] for f in funcs} | called & s.code
        while True:
            I = follow(starts); two = {}; known = len(tables)
            for a in jumps:
                x = I.get(a, {}).get(s.ins[a].a)
                if x and all(t == 'back' or t in s.table for t in x) and f'{a:X}' not in os.environ.get('TMX_NOT_TWO', '').split(): two[a] = (tuple(sorted(t for t in x if t != 'back')), 'back' in x)   # TMX_NOT_TWO: only for looking for mistakes
                elif not x:                                           # a `switch` as the compiler makes it: more than n? else the word at table + 4 * number
                    b = [y for y in range(a - 4 * 24, a, 4) if y in s.code]; cut = max([y for y in b if y in s.heads or s.ins[y].op in BRANCH and s.ins[y].op not in COND or s.ins[y].op in IND], default=a - 100); b = [y for y in b if y >= cut]
                    made = lambda r, y: next((z for z in reversed(b) if z < y and s.ins[z].op in SETS and s.ins[z].t == r), None); y = made(s.ins[a].a, a)
                    if y and s.ins[y].op == 'rotqby' and (z := made(s.ins[y].a, y)) and s.ins[z].op == 'lqx':
                        base = [v for r in (s.ins[z].a, s.ins[z].b) for v in I.get(z, {}).get(r, ()) if type(v) is int]; n = [s.ins[v].i for v in b if s.ins[v].op == 'clgti'][-1:]
                        if len(base) == len(n) == 1 and n[0] < 64:
                            to = [W.get(base[0] + 4 * k, 1) for k in range(n[0] + 1)]
                            if all(t in s.table for t in to): two[a] = tables[a] = (tuple(sorted(set(to))), False)
            heads = {s.owner[t] for a, (ts, _) in two.items() for t in ts if s.owner[t] != s.owner[a]}; pure = {w for at, x in s.data for (w,) in struct.iter_unpack('>I', x[:len(x) & ~3])} | {s.ins[a].i & 0x3FFFF for a in s.code if s.ins[a].op in ('il', 'iohl')}
            less = {f for f in starts if f in called or f in pure or s.owner[f] not in heads}
            if less == starts and known == len(tables): break
            starts = less
        bad = {s.owner[a] for a in jumps if a not in two}             # a jump nobody understands may lead to any label of its own function
        s.two = {a: x for a, x in two.items() if s.owner[a] not in bad}
        for a in s.code:                                              # with a change to the interrupts, to a place that is known
            x = I.get(a, {}).get(s.ins[a].a) if s.ins[a].op == 'bi' and s.mem[a] >> 14 & 0x30 else None
            if x and len(x) == 1 and (t := min(x)) != 'back' and t in s.table: s.goes[a] = t
    def polls(s, t, a):  # a short backward loop that only reads: local store may be changed by others meanwhile
        return a < 0x40000 and t <= a and a - t < 256 and not any(x in s.ins and s.ins[x] and s.ins[x].op in EFFECT for x in range(t, a, 4)) and not any(t <= x < a for x in s.site.values())

# What a function leaves behind by the rules of the SPU's C: r80 to r127, the link, the stack, r2 and the result r3. ARGS: what may be handed to a function nobody knows; the
# rules allow more, but only registers matter here that a function called before left alone or returned
KEPT = (1 << 128) - (1 << 80) | 0xF; ARGS = int(os.environ.get('TMX_ARGS', '0xFFF'), 0)
STAYS = (1 << 128) - (1 << 80) | 2                                   # the registers that a function gives back as they were, by the same rules
# Two programs of the sound engine, made by a C++ compiler and by hand, started only at their entry, in which every jump through a register is understood and that recordings run: there calls hand over only what somebody reads (keeps, ways, build_in). By their sha1: another copy of the game with another
# sound engine is translated without these rules. TMX_SPU_CLOSELY=0 while translating: none
class Function:
    """Inside a function the registers are local variables. c.r holds them wherever somebody else can look: before a call those that the callee may read or
    write, at every way out all that may have changed. `dirty` is what may be newer in the variables than in c.r, `live` what is still needed there; being
    written back at the end counts as needed. This class works both out and writes the plain version, in which every instruction is the function of spu.h."""
    def __init__(s, p, f):
        s.p = p; s.f = f; s.ints = worked_out(s); s.me = f[0]; s.inside = set(f); s.B = 'B + ' if p.pic else ''; s.enter = [a for a in f if a in p.enter]; s.reads = {}; s.writes = 0; s.jumps = False; labels = set(s.enter); s.step = {}; s.lv = {}
        for n, a in enumerate(f):
            i = p.ins[a]
            if i.op in BRANCH and i.op not in ('brsl', 'brasl') and target(a, i) in s.inside: labels.add(target(a, i))
            if i.op in IND and i.a not in p.link[s.me] and a not in p.two: s.jumps = True
        s.labels = labels; s.blocks = []
        for n, a in enumerate(f):
            if a in labels or not n or f[n - 1] + 4 != a or p.ins[f[n - 1]].op in ENDS or p.ins[f[n - 1]].op in BRANCH or p.ins[f[n - 1]].op in IND: s.blocks.append([])
            s.blocks[-1].append(a)
        s.next = {b[0]: s.after(b[-1]) for b in s.blocks}; s.start = {b[0]: b for b in s.blocks}; s.dirty = dict.fromkeys(s.start, 0); s.live = dict.fromkeys(s.start, 0)
    def after(s, a):  # where the block that ends at a goes on inside the function
        i = s.p.ins[a]; to = []
        if i.op in BRANCH and i.op not in ('brsl', 'brasl') and target(a, i) in s.inside: to.append(target(a, i))
        if a in s.p.two: to += [t for t in s.p.two[a][0] if t in s.inside]
        if i.op not in ENDS and a + 4 in s.inside: to.append(a + 4)
        return to
    def callee(s, a):  # (reads, writes) of the function an instruction calls
        i = s.p.ins[a]; t = target(a, i) if i.op != 'bisl' else None
        if t is None or t not in s.p.table: return ALL if not s.p.closely else KEPT | s.p.args, ALL
        g = s.p.f[s.p.owner[t]]; return g.reads.get(t, 0), g.writes
    def leads(s):  # what counts where the function goes on somewhere through a register
        m = 0
        for a in s.f:
            if s.p.ins[a].op in IND and s.p.ins[a].a not in s.p.link[s.me] and a not in s.p.two: m |= s.p.matter(a)
        return m
    def stays(s, a):  # what is in the variables after a call as it was before: no need to fetch it again
        i = s.p.ins[a]; t = target(a, i) if i.op != 'bisl' else None
        if not s.p.closely: return 0
        return (STAYS if t is None or t not in s.p.table else s.p.same[s.p.owner[t]]) & ~(1 << i.t)
    def calls(s, a): i = s.p.ins[a]; return i.op in ('brsl', 'brasl', 'bisl') and not (i.op != 'bisl' and target(a, i) == a + 4)
    def flow(s):
        """One round of both analyses; true when anything grew."""
        p = s.p; old = s.writes, dict(s.reads), dict(s.dirty), dict(s.live); s.at = {}
        for b in s.blocks:
            d = s.dirty[b[0]]
            for a in b:
                i = p.ins[a]; before = d
                if i.op in SETS: d |= 1 << i.t; s.writes |= 1 << i.t
                if s.calls(a): r, w = s.callee(a); s.writes |= w; M = p.matter(a); s.step[a] = d & (r | w) & M, d & ~(r | w) & M, 0; d &= ~(r | w) | s.stays(a) & ~M   # what was not written back, because nobody needs it, is still newer in the variable
                s.at[a] = before, d                               # dirty before and after
                if i.op in BRANCH and not s.calls(a) and target(a, i) not in s.inside and target(a, i) in p.table: s.writes |= p.f[p.owner[target(a, i)]].writes
            for t in p.two.get(b[-1], ((),))[0]:
                if t not in s.inside: s.writes |= p.f[p.owner[t]].writes
            if p.ins[b[-1]].op not in ENDS and b[-1] + 4 not in s.inside and b[-1] + 4 in p.table: s.writes |= p.f[p.owner[b[-1] + 4]].writes
            for t in s.next[b[0]]: s.dirty[t] |= d
        for b in reversed(s.blocks):
            v = 0
            for t in s.next[b[0]]: v |= s.live[t]
            a = b[-1]; i = p.ins[a]
            if i.op not in ENDS and a + 4 not in s.inside: v |= s.at[a][1] & p.matter(~a) | s.tail(a + 4)
            for a in reversed(b): s.la[a] = v; v = s.back(a, v); s.lv[a] = v
            s.live[b[0]] |= v
        for a in s.enter: s.reads[a] = (ALL if not p.closely else s.live.get(a, 0) | KEPT | s.leads()) if s.jumps else s.live.get(a, 0)
        if s.jumps: s.writes = ALL                                  # it may go on anywhere
        return old != (s.writes, s.reads, s.dirty, s.live)
    la = property(lambda s: s.__dict__.setdefault('_la', {}))       # live after an instruction
    def tail(s, t): return s.p.f[s.p.owner[t]].reads.get(t, 0) if t in s.p.table else 0   # what the function that takes over reads: it finds it in c.r, so it is no use of the variable, but callers must know
    def back(s, a, v):
        """What is live before a, from what is live after it."""
        i = s.p.ins[a]; d0 = s.at[a][0] & s.p.matter(a)
        if s.calls(a):
            r, w = s.callee(a); w &= ~s.stays(a); s.step[a] = *s.step[a][:2], v & w; return (v & ~w | s.step[a][0] | s.step[a][1] | r) & ~(1 << i.t) | uses(i)   # also what looks dead: nobody knows where a callee that does not return goes on
        if i.op in SETS: v &= ~(1 << i.t)
        v |= uses(i)
        if i.op in IND or i.op in ENDS and i.op not in ('br', 'bra') or i.op in HALT or i.op in UNKNOWN: v |= d0
        if i.op in ('br', 'bra') or i.op in COND:
            t = target(a, i)
            if t not in s.inside: v |= d0 | s.tail(t)
        for t in s.p.two.get(a, ((),))[0]:
            if t not in s.inside: v |= s.tail(t)
        return v
    def out(s, m):  # the way out with these registers written back first
        if not m: return 'return n;'
        return f'goto {s.outs.setdefault(m, f"X{len(s.outs)}")};'

    def text(s, resume, heads):
        """The plain version. The quick one jumps into it where a value is not what it counts on (resume); a loop that starts again goes back to the quick one (heads)."""
        p = s.p; B = s.B; used = 0; o = []; s.outs = {}; s.heads = heads
        for b in s.blocks:
            if b[0] in s.labels and b[0] not in resume: o.append(f'L{b[0]:X}:')
            o.append(f'SPU_HIT("{p.name}", 0x{b[0]:X}, {len(b)}, 1)')
            for a in b:
                if a in resume: o.append(f'L{a:X}:')
                used |= uses(p.ins[a]) | (1 << p.ins[a].t if p.ins[a].op in SETS else 0); o.append(s.one(a))
            if p.ins[b[-1]].op not in ENDS and (b is s.blocks[-1] or s.blocks[s.blocks.index(b) + 1][0] != b[-1] + 4): o.append(s.goto(b[-1] + 4, s.at[b[-1]][1] & p.matter(~b[-1])))
        for a in resume: used |= s.lv[a]
        for x in s.step.values(): used |= x[0] | x[1] | x[2]
        for m, name in s.outs.items(): o.append(f'{name}: {save(m)}return n;')
        head = [f"SPU_FN({p.name}_{s.me:05X}x) {{"]
        if p.pic: head.append('const u32 B = c.bias;')
        head.append('[[maybe_unused]] u32 n;' + (' V ' + ', '.join(f'r{r}' for r in regs(used)) + ';' if used else ''))
        rows = [f'case 0x{a:X}: {load(s.lv[a])}goto L{a:X};' for a in sorted(resume)]
        head.append(f"switch (pc{' - B' if p.pic else ''}) {{\n" + '\n'.join(rows) + f'\ndefault: return spu_odd(c, ls, pc); }}')
        return '\n'.join(head + o + ['}'])
    def goto(s, t, dirty, back=None):
        p = s.p; B = s.B
        if t in s.inside:
            poll = f'SPU_SYNC(ls); if (c.int_enabled) [[unlikely]] if ((n = spu_interrupt(c, {B}0x{t:X}, true)) != {B}0x{t:X}) {s.out(dirty & s.live[t])} ' if back is not None and p.polls(t, back) else ''
            return poll + (f'if (c.wait) c.wait--; else {{ {save(dirty & s.live[t])}[[clang::musttail]] return {p.name}_{s.me:05X}(c, ls, {B}0x{t:X}); }} goto L{t:X};' if back is not None and p.pos(t) <= p.pos(back) and t in s.heads else f'goto L{t:X};')
        if t in p.owner and t in p.table: return save(dirty) + f'[[clang::musttail]] return {p.name}_{p.owner[t]:05X}(c, ls, {B}0x{t:X});'
        return save(dirty) + f'return ({B}0x{t:X}) & 0x3FFFC;'
    def one(s, a):
        p = s.p; i = p.ins[a]; B = s.B; op = i.op; w = p.mem[a]; P = f'{B}0x{a:X}'; N = f'{B}0x{a + 4:X}'; de = w >> 14 & 0x30; d0, d1 = s.at[a]; d0 &= p.matter(a); r = lambda n: f'r{n}'
        if op in UNKNOWN: return f'{save(d0)}spu_bad(c, {P}, "{op}");'
        if op == 'link': return f'r{i.t} = spu::word0(0x{i.i:X});'      # what a call leaves in the link register (Program.build_in)
        if op in ('br', 'bra'): return s.goto(target(a, i), d0, a)
        if op in COND: return f'if ({COND[op] % r(i.t)}) {{ {s.goto(target(a, i), d0, a)} }}'
        if op in ('brsl', 'brasl'):
            t = target(a, i); l = f'r{i.t} = spu::word0({N});'
            if t == a + 4: return l
            before, rest, again = s.step[a]; f = f'spu_call(c, ls, {p.name}_{p.owner[t]:05X}, {B}0x{t:X})' if t in p.table else f'spu_call_outside(c, ls, ({B}0x{t:X}) & 0x3FFFC, {N})'
            return f'{l} {save(before)}if ((n = {f}) != {N}) {s.out(rest)} {load(again)}'
        inter = f'spu::interrupts(c, {de}); ' if de else ''; on = de & 0x30 == 0x10   # interrupts are let in: one that waits comes before the next instruction
        if op == 'bisl': before, _, again = s.step[a]; return f'{{ u32 to = spu::go(r{i.a}); r{i.t} = spu::word0({N}); {save(before)}{inter}{"if ((n = spu_interrupt(c, to, true)) != to) return n; " if on else ""}if ((n = spu_call_at(c, ls, k_{p.name}, {"B" if B else 0}, to, {N})) != {N}) return n; {load(again)}}}'
        if a in p.two:
            o = f'{{ const u32 to = spu::go(r{i.a}); '
            for t in p.two[a][0]: o += f'if (to == 0x{t:X}) {{ {s.goto(t, s.at[a][0] if t in s.inside else d0, a)} }} '   # the compiler makes a switch of many
            return o + f'{save(d0)}return to; }}'
        if op in IND: # where it goes is looked up by the quick version
            go = f'spu::go(r{i.a})'; out = save(d0); jump = f'{inter}{out}return ' + (f'spu_interrupt(c, {go}, true);' if on else f'{go};') if i.a in p.link[s.me] else f'{inter}pc = {go}; {out}' + ('if ((n = spu_interrupt(c, pc, true)) != pc) return n; ' if on else '') + f'[[clang::musttail]] return spu_jump_{p.name}(c, ls, pc);'
            return jump if op == 'bi' else f'if ({COND[PLAIN[op]] % r(i.t)}) {{ {jump} }}'
        if op == 'iret': return f'{inter}{save(d0)}return spu_interrupt(c, c.srr0, true);' if on else f'{inter}{save(d0)}return c.srr0;'
        if op in ('stop', 'stopd'): return f'{save(d0)}return spu_stop(c, ls, {i.i if op == "stop" else 0x3FFF}, {N});'
        if op in HALT: return f'if (spu::{op}(r{i.a}, {r(i.b) if HALT[op] == "b" else i.i})) {{ {save(d0)}return spu_stop(c, ls, 0x10000, {P}); }}'
        o = insn_text(i, P, r); h = lambda n: f'spu::hidden(r{n})' if n in s.ints else f'r{n}'
        if op in HOST: o = text(op, r(i.t), h(i.a), h(i.b), h(i.c), i.i, P)
        if op[:3] == 'stq': o = text(op, h(i.t), r(i.a), r(i.b), '', i.i, P)
        return sizes(p, a, i) + o + (f' SPU_SIZE("{p.name}", 0x{a:X}, {i.t if op == "fi" else 128}, r{i.t})' if op == 'fi' or op in SUM else '') + (f' if (c.int_enabled) [[unlikely]] if ((n = spu_interrupt(c, {N}, false)) != {N}) {s.out(d1 & s.la[a])}' if op in ('rdch', 'wrch') else '')
# TMX_SPU_DOUBT=1 while translating (never for a program that is played): what nobody should miss is made rubbish, at calls and returns, and after every call the registers that are not fetched again are looked at
DOUBT = os.environ.get('TMX_SPU_DOUBT') == '1'
def rubbish(m): return ''.join(f'c.r[{r}] = spu::rubbish({r}); ' for r in regs(m)) if DOUBT and m else ''
def quad(x): return f'spu::quad(0x{x >> 64:X}, 0x{x & (1 << 64) - 1:X})'
def save(m): return ''.join(f'c.r[{r}] = spu::hidden(r{r}); ' for r in regs(m))
def load(m): return ''.join(f'r{r} = c.r[{r}]; ' for r in regs(m))

SUM = {'fa': 'ab', 'fs': 'ab', 'fm': 'ab', 'fma': 'abk', 'fms': 'abk', 'fnms': 'abk'}; ORDER = {'fceq': 'ab', 'fcmeq': 'ab', 'fcgt': 'ab', 'fcmgt': 'ab', 'cflts': 'a', 'cfltu': 'a'}
ALONE = set('ai a sf sfi and andc andi andbi or ori xor xori selb shli rotmi rotmai ceq ceqi cgt cgti clgt clgti mpyi mpy mpyu mpya mpyh xshw'.split())   # spu.h has these for the first word alone, too
FIRST = {**dict.fromkeys('shlqby shlqbybi rotqby rotqbybi rotqmby rotqmbybi shlqbi rotqbi rotqmbi'.split(), 'b'), **dict.fromkeys('cbx chx cwx cdx'.split(), 'ab'), **dict.fromkeys('cbd chd cwd cdd fsm fsmh fsmb'.split(), 'a')}   # operands of which only the first word is used
WORD = {'brz': '!s%d', 'brnz': 's%d', 'brhz': '!(s%d & 0xFFFF)', 'brhnz': '(s%d & 0xFFFF)'}
# The compiler calculates with constants while it compiles, and does not know that denormals are zero here: 0 - 0x800011E0 became 0x000011E0. It does so only when it knows every operand.
# So no single precision instruction may get nothing but values that the compiler can work out: constants are made with spu::hidden, and what integer instructions made ("soft") goes
# through it on the way to the local store or c.r (from where it could come back), and to a float instruction that has no other operand. Integer instructions get known values as literals, there the compiler is right.
HOST = {*SUM, *ORDER, 'dfa', 'dfs', 'dfm', 'dfma', 'dfms', 'dfnms', 'dfnma', 'fesd', 'frds'}; OPAQUE = HOST | {'lqd', 'lqx', 'lqa', 'lqr', 'rdch', 'rchcnt', 'fscrrd'}
def worked_out(f): return {f.p.ins[a].t for a in f.f if f.p.ins[a].op in SETS and f.p.ins[a].op not in OPAQUE}   # registers whose value the compiler might know
# With one operand the compiler cannot know, these have a result it cannot know either, unless all bits of the result are known to facts.py too, and then it is hidden
KEEPS = set('shlqbyi rotqbyi rotqmbyi shlqbii rotqbii rotqmbii ai ahi sfi sfhi andi andhi andbi ori orhi orbi xori xorhi xorbi shli rotmi rotmai roti shlhi rothmi rotmahi rothi csflt cuflt'.split())
SMALL, FINITE = 42, 128                                             # what a float is taken to be below, as a power of two: before arithmetic, before comparisons
class Quick:
    """The version that runs. It knows more about the registers (facts.py) and takes for granted that floats are not huge: the SPU counts on where the host has infinity and
    NaN. Every such value is looked at once, and before the next store, channel instruction or branch the results of these looks are tested together (commit). If one was wrong
    the registers go back to what they were before the first look, and the plain version goes on from there. s5 is the first word of r5."""
    def __init__(s, f):
        s.f = f; s.p = f.p; s.seen = {}; s.B = f.B; p = s.p; s.resume = None; s.n = 0; s.again = set(); s.outs = {}; s.last = {b[-1]: k for k, b in enumerate(f.blocks)}; s.heads = {t for b in f.blocks for t in f.next[b[0]] if p.pos(t) <= p.pos(b[-1])}
        led = {t for b in f.blocks if b[-1] in p.two for t in f.next[b[0]]}; s.free = {b[0] for b in f.blocks if b[0] == f.me or b[0] in p.enter and b[0] not in p.back and b[0] not in led}   # entered with anything in the registers
        s.vectors(); s.lazy_in = collections.defaultdict(set); s.soft_in = collections.defaultdict(set); s.wants(); s.facts()
        if s.moves(): s.wants(); s.facts()
    def vectors(s):
        """Pointers and counters that are only added to and used as addresses in a loop: `ai` leaves the vector as it is there and changes the scalar alone (lazy). The register is then
        lined(r5, s5): every word is as much further as the first. s.slim: the additions for which that pays, where nothing in the loop wants the other words."""
        f = s.f; p = s.p; loops = [(p.pos(t), p.pos(b[-1])) for b in f.blocks for t in f.next[b[0]] if p.pos(t) <= p.pos(b[-1])]; deep = {b[0]: sum(x <= p.pos(b[0]) and p.pos(b[-1]) <= y for x, y in loops) for b in f.blocks}; D = dict.fromkeys(f.start, 0); s.slim = set(); more = True
        while more:
            more = False
            for b in reversed(f.blocks):
                v = 0
                for t in f.next[b[0]]: v |= D[t] if deep[t] >= deep[b[0]] else 0
                for a in reversed(b):
                    i = p.ins[a]
                    if f.calls(a): v = v & ~(f.callee(a)[1] & ~f.stays(a)) & ~(1 << i.t) | f.step[a][0]; continue
                    if i.op == 'ai' and deep[b[0]] and not v >> i.t & 1: s.slim.add(a)
                    elif a in s.slim: s.slim.remove(a)
                    wanted = i.op not in SETS or v >> i.t & 1; v &= ~(1 << i.t) if i.op in SETS else ALL
                    if i.op in ALONE or i.op in ('shlqbyi', 'rotqbyi') and not i.i:
                        if wanted: v |= uses(i)
                    elif i.op[:2] == 'st' and i.op[:4] in ('stqd', 'stqx', 'stqa', 'stqr'): v |= 1 << i.t
                    elif i.op[:3] == 'lqx' or i.op[:3] == 'lqd' or i.op in COND or i.op in IND or i.op == 'wrch': pass
                    else: v |= sum({1 << {'a': i.a, 'b': i.b, 'k': i.c, 't': i.t}[x] for x in (USES.get(i.op) or SIG.get(i.op, '')) if x in 'abkt' and x not in FIRST.get(i.op, '')})
                if v & ~D[b[0]]: D[b[0]] |= v; more = True
    def v(s, r): return f'spu::lined(r{r}, s{r})' if r in s.lazy else f'r{r}'
    def opaque(s, r): return f'spu::hidden({s.v(r)})' if r in s.soft else s.v(r)
    def moves(s):  # shuffles and turns that only move whole words
        n = len(s.p.moves)
        for b in s.f.blocks:
            s.seen = {}; s.block(b[0])
            for a, k in s.seen.items():
                i = s.p.ins[a]
                if i.op == 'shufb': s.p.moves[a] = sorted({(i.a, i.b)[x] for x in facts.words(k) if x is not None})
                else: s.p.moves[a] = [i.a]
        return len(s.p.moves) > n
    def regs_of(s, i, names): return [{'a': i.a, 'b': i.b, 'k': i.c}[x] for x in names]
    def wants(s):
        """Registers that every way on uses as floats before they change: better looked at once before a loop than in it, and before their words are spread by shuffles (moves)."""
        f = s.f; s.want = {b[0]: {} for b in f.blocks}; s.who = {b[0]: collections.defaultdict(set) for b in f.blocks}; s.whom = {}   # who: the instructions that want it, whom: the same behind a move
        s.want = {b[0]: None for b in f.blocks}
        for n in range(30):
            old = dict(s.want)
            for b in reversed(f.blocks):
                op = f.p.ins[b[-1]].op; ways = 1 if op in ('br', 'bra') else 2 if op in COND else 99 if op in IND or op in ENDS else 1
                t = [s.want[x] for x in f.next[b[0]] if s.want[x] is not None]; u = {}; who = collections.defaultdict(set)
                if t and len(f.next[b[0]]) == ways:
                    for r in set.intersection(*[set(x) for x in t]): u[r] = max(x[r] for x in t); who[r] = set().union(*[s.who[x][r] for x in f.next[b[0]]])
                for a in reversed(b):
                    i = f.p.ins[a]
                    if f.calls(a): u = {r: e for r, e in u.items() if not (f.callee(a)[1] & ~f.stays(a)) >> r & 1}
                    if i.op in SETS:
                        e = u.pop(i.t, None); w = who.pop(i.t, set())
                        if e is not None and a in f.p.moves:
                            for r in f.p.moves[a]:
                                x = f.p.limits.get(f'{a:X}:{r}', 999)
                                if x <= SMALL: u[r] = min(u.get(r, FINITE), x); who[r] = who[r] | {a}; s.whom[a, r] = x
                    if (i.op in SUM or i.op in ORDER) and a not in f.p.rare and not f.p.big(a):
                        for r in s.regs_of(i, SUM.get(i.op) or ORDER[i.op]): u[r] = min(u.get(r, FINITE), f.p.limit(a, r)); who[r] = who[r] | {a}
                s.want[b[0]] = u; s.who[b[0]] = who
            if old == s.want: break
    def facts(s):
        f = s.f; s.assume = {}; rounds = collections.Counter(); todo = []
        for b in f.blocks:
            if b[0] in s.free: s.assume[b[0]] = {r: (0, 0, 0, e, 0) for r, e in s.want[b[0]].items() if f.live[b[0]] >> r & 1}; todo.append(b[0])
        while True:
            while todo: s.settle(todo.pop(0), todo, rounds)
            rest = [b[0] for b in f.blocks if b[0] not in s.assume]
            if rest: s.assume[rest[0]] = {}; todo.append(rest[0]); continue   # never reached as far as anybody can see
            for b in f.blocks: s.settle(b[0], todo, rounds)          # what a block takes care of depends on what the next ones count on: once more with the final facts
            if not todo: break
    def settle(s, b, todo, rounds):
        s.block(b)
        for t, st, lazy, soft in s.leave:
            lazy = {r for r in lazy if s.f.live[t] >> r & 1}; soft = {r for r in soft if s.f.live[t] >> r & 1}
            if not soft <= s.soft_in[t]: s.soft_in[t] |= soft; t in todo or todo.append(t)
            if t in s.free:
                if not lazy <= s.lazy_in[t]: s.lazy_in[t] |= lazy; t in todo or todo.append(t)
                assert all(st.get(r, facts.NONE)[3] is not None for r in s.assume[t]) or s.f.p.rare, 'an entry'
                continue
            old = s.assume.get(t); new = {}
            if not lazy <= s.lazy_in[t]: s.lazy_in[t] |= lazy; t in todo or todo.append(t)
            for r, x in (st if old is None else old).items():
                if not s.f.live[t] >> r & 1: continue
                if old is not None:
                    x = facts.meet(x, st.get(r, facts.NONE))
                    if x[3] is not None and x[3] > (old[r][3] if old[r][3] is not None else 999) and rounds[t] > 6: x = (*x[:3], FINITE, x[4])
                if x != facts.NONE: new[r] = x
            assert all(x[4] != 1 or x[3] is not None for x in new.values()), 'raw and of any size'
            if new != old: s.assume[t] = new; rounds[t] += 1; t in todo or todo.append(t)
    # --- one block. s.o: its text, s.st: facts, s.pend: values looked at and not yet tested, by the limit, s.held: registers that would be written back then
    def get(s, r): return s.st.get(r, facts.NONE)
    def name(s, x): s.n += 1; return f'{x}{s.n}'
    def begin(s, a):  # the first look: from here the plain version would start again. a < 0: behind that instruction
        if s.open: return
        s.open = True; m = s.f.at[a][0] & s.f.lv[a] if a >= 0 else s.f.at[~a][1] & s.f.la[~a]; s.at0 = a if a >= 0 else ~a + 4; s.held = {r: [None, s.get(r)[4] == 1] for r in regs(m)}   # None: still in the register's variable
    def look(s, a, r, e, who=None):
        s.begin(a)
        if e in s.pend: s.o.append(f'{s.pend[e]} = spu::worst({s.pend[e]}, spu::size({s.v(r)}));')
        else: s.pend[e] = s.name('w'); s.o.append(f'V {s.pend[e]} = spu::size({s.v(r)});')
        s.o[-1] += f' SPU_LOOK("{s.p.name}", {sites(who or [a])}, {r}, r{r}, {e})'
        x = s.get(r); s.st[r] = (*x[:3], e, x[4])
    def differs(s, a, text):  # a value that must be 0
        s.begin(a); s.o.append(f'SPU_SAME("{s.p.name}", {sites([a])}, {text})')
        if 0 in s.pend: s.o.append(f'{s.pend[0]} = _mm_or_si128({s.pend[0]}, {text});')
        else: s.pend[0] = s.name('w'); s.o.append(f'V {s.pend[0]} = {text};')
    def commit(s):
        assert s.open == bool(s.pend)
        if not s.pend: return
        t = [w if e == 0 else f'spu::large({w}, {e})' for e, w in s.pend.items()]; x = t[0]
        for y in t[1:]: x = f'_mm_or_si128({x}, {y})'
        s.o.append(f'if (spu::any({x})) [[unlikely]] {{ ' + ''.join(f'c.r[{r}] = {f"spu::canon({v or s.v(r)})" if raw else v or s.v(r)}; ' for r, (v, raw) in s.held.items()) + f'pc = {s.B}0x{s.at0:X}; goto slow; }}'); s.pend = {}; s.open = False; s.held = {}; s.again.add(s.at0)
    def cv(s, *rs):  # the bits themselves are wanted
        for r in rs:
            x = s.get(r)
            if x[4] == 1: s.o.append(f'r{r} = spu::canon(r{r});'); s.st[r] = (*x[:4], 2)
    def set(s, r, fact, text, word=None, soft=False):  # soft: the compiler might know the value
        if s.open and r in s.held and not s.held[r][0]: s.keep(r)
        s.lazy.discard(r); s.soft.discard(r)
        if facts.known(fact): text = f'spu::hidden({quad(fact[1])})'
        elif soft: s.soft.add(r)
        s.est = {b: x for b, x in s.est.items() if b != r and x[1] != r}
        s.o.append(f'r{r} = {text};'); s.o.append(f's{r} = {word or (f"spu::w0_raw(r{r})" if fact[4] == 1 else f"spu::w0(r{r})")};'); s.st[r] = fact
        if fact == facts.NONE: del s.st[r]
    def keep(s, r):
        v = s.name('o'); w = f'p{v[1:]}'
        if r in s.lazy: s.o.append(f'V {v} = r{r}; u32 {w} = s{r};'); s.held[r][0] = f'spu::lined({v}, {w})'
        else: s.o.append(f'V {v} = r{r};'); s.held[r][0] = v
    def back(s, m):  # written back, without a change to what is known
        return ''.join(f'c.r[{r}] = {f"spu::canon(r{r})" if s.get(r)[4] == 1 else s.opaque(r)}; ' for r in regs(m))
    def out(s, m): return f'goto {s.outs.setdefault(s.back(m), f"X{len(s.outs)}")};' if m else 'return n;'
    def edge(s, a, t):  # what the block at t takes for granted
        A = s.assume.get(t)
        for r in list(regs(s.f.live[t])):
            x = s.get(r); e = s.want[t].get(r)
            if e is not None and x[3] is None and not facts.known(x) and (A is None or r in A and A[r][3] is not None): s.look(a, r, e, s.who[t][r])
            elif t in s.free and r in A and x[3] is not None and x[3] > A[r][3]: s.look(a, r, A[r][3], s.who[t][r])   # the way in there is fixed
            if x[4] == 1 and A is not None and (r not in A or A[r][4] != 1): s.cv(r)
    def block(s, b):
        f = s.f; p = s.p; s.o = []; s.st = {r: x for r, x in s.assume[b].items()}; s.pend = {}; s.open = False; s.held = {}; s.est = {}; s.leave = []; s.lazy = set(s.lazy_in[b]); s.soft = set(s.soft_in[b]); bl = f.start[b]
        if b in p.hooks: s.hook(p.hooks[b])
        if b in p.skips: s.skip(b, *p.skips[b])
        for a in bl: s.one(a)
        a = bl[-1]
        if p.ins[a].op not in ENDS and not (p.ins[a].op in COND or p.ins[a].op in IND): s.on(a, a + 4)
        return '\n'.join(s.o)
    def hook(s, h):  # nothing has been looked at yet in this block, so there is nothing to test or to put back. What was known of the changed registers is forgotten
        name, changed, read = h; s.cv(*changed, *read); w = {r: s.name('h') for r in changed}
        s.o.append(f'if ({name}) {{ ' + ''.join(f'V {w[r]} = {s.v(r)}; ' for r in changed) + f'{name}(ls, {"B" if s.B else 0}, {", ".join([w[r] for r in changed] + [s.v(r) for r in read])}); ' + ''.join(f'r{r} = {w[r]}; s{r} = spu::w0(r{r}); ' for r in changed) + '}')
        lazy = [r for r in changed if r in s.lazy]
        if lazy: s.o[-1] += ' else { ' + ''.join(f'r{r} = {s.v(r)}; ' for r in lazy) + '}'
        for r in changed: s.st.pop(r, None); s.lazy.discard(r)
    def skip(s, b, name, to, changed, read):  # as at the end of a block: the way on to `to` with all that is counted on there, but only if the native version did it
        assert to in s.f.inside and to in s.f.start and not s.lazy & set(changed); s.edge(b, to); s.cv(*read); s.commit(); w = {r: s.name('h') for r in changed}
        s.o.append(f'if ({name}) {{ V {", ".join(w.values())}; if ({name}(c, ls, {", ".join([s.v(r) for r in read] + list(w.values()))})) {{ ' + ''.join(f'r{r} = {x}; s{r} = spu::w0(r{r}); ' for r, x in w.items()) + f'goto L{to:X}; }} }}')
        s.leave.append((to, {r: x for r, x in s.st.items() if r not in changed}, set(s.lazy), s.soft - set(changed)))
    def on(s, a, t):  # falls through
        f = s.f
        if t in f.inside:
            s.edge(~a, t); s.commit(); s.leave.append((t, dict(s.st), set(s.lazy), set(s.soft)))
            k = s.last[a]
            if k + 1 == len(f.blocks) or f.blocks[k + 1][0] != t: s.o.append(f'goto L{t:X};')
        else: s.commit(); s.o.append(s.goto(t, f.at[a][1] & s.p.matter(~a)))
    def goto(s, t, dirty, back=None):
        p = s.p; B = s.B; f = s.f
        if t in f.inside: return (f'SPU_SYNC(ls); if (c.int_enabled) [[unlikely]] if ((n = spu_interrupt(c, {B}0x{t:X}, true)) != {B}0x{t:X}) {s.out(dirty & f.live[t])} ' if back is not None and p.polls(t, back) else '') + f'goto L{t:X};'
        if t in p.owner and t in p.table: return s.back(dirty) + f'[[clang::musttail]] return {p.name}_{p.owner[t]:05X}(c, ls, {B}0x{t:X});'
        return s.back(dirty) + f'return ({B}0x{t:X}) & 0x3FFFC;'
    def one(s, a):
        f = s.f; p = s.p; i = p.ins[a]; B = s.B; op = i.op; w = p.mem[a]; P = f'{B}0x{a:X}'; N = f'{B}0x{a + 4:X}'; de = w >> 14 & 0x30; d0, d1 = f.at[a]; d0 &= p.matter(a); r = s.v; o = s.o; on = de & 0x30 == 0x10
        inter = f'spu::interrupts(c, {de}); ' if de else ''
        if op in ('nop', 'lnop', 'hbr', 'hbra', 'hbrr'): return
        if op in UNKNOWN: s.commit(); o.append(f'{s.back(d0)}spu_bad(c, {P}, "{op}");'); return
        if op in ('br', 'bra') or op in COND:
            t = target(a, i)
            if t in f.inside: s.edge(a, t)
            if op in COND and a + 4 in f.inside: s.edge(a, a + 4)
            s.commit()
            if t in f.inside: s.leave.append((t, dict(s.st), set(s.lazy), set(s.soft)))
            g = s.goto(t, d0, a); o.append(g if op in ('br', 'bra') else f'if ({WORD[op] % i.t}) {{ {g} }}')
            if op in COND: s.on(a, a + 4)
            return
        if op == 'link': s.set(i.t, facts.const(i.i << 96), f'spu::word0(0x{i.i:X})', f'0x{i.i:X}'); return
        if op in ('brsl', 'brasl'):
            t = target(a, i); lf = (0xF & ~(a + 4)) << 96 | facts.FIRST, ((a + 4) & 0xF) << 96; lf = facts.const((a + 4) << 96) if not p.pic else (*lf, 0, None, 0)
            if t != a + 4: s.commit()
            s.set(i.t, lf, f'spu::word0({N})', N)
            if t == a + 4: return
            before, rest, again = f.step[a]; g = f'spu_call(c, ls, {p.name}_{p.owner[t]:05X}, {B}0x{t:X})' if t in p.table else f'spu_call_outside(c, ls, ({B}0x{t:X}) & 0x3FFFC, {N})'
            o.append(f'{s.back(before)}{rubbish(d0 & ~before & ~rest & ~(1 << i.t)) if p.closely else ""}if ((n = {g}) != {N}) {s.out(rest)} {fetch(again)}' + (doubt := s.doubt(a, P) if DOUBT else ''))
            for x in regs(f.callee(a)[1] & ~f.stays(a)): s.st.pop(x, None); s.lazy.discard(x); s.soft.discard(x)
            s.est = {}
            return
        if op == 'bisl':
            s.commit(); before, _, again = f.step[a]; o.append(f'{{ u32 to = s{i.a} & 0x3FFFC;'); s.set(i.t, facts.NONE, f'spu::word0({N})', N)
            o.append(f'{s.back(before)}{inter}{"if ((n = spu_interrupt(c, to, true)) != to) return n; " if on else ""}if ((n = spu_call_at(c, ls, k_{p.name}, {"B" if B else 0}, to, {N})) != {N}) return n; {fetch(again)}}}'); keep = f.stays(a); s.st = {r_: x for r_, x in s.st.items() if keep >> r_ & 1}; s.est = {}; s.lazy = {x for x in s.lazy if keep >> x & 1}; s.soft = {x for x in s.soft if keep >> x & 1}; return
        if a in p.two:
            for t in p.two[a][0]:
                if t in f.inside: s.edge(a, t)
            s.commit(); o.append(f'{{ const u32 to = s{i.a} & 0x3FFFC;')
            for t in p.two[a][0]:
                if t in f.inside: s.leave.append((t, dict(s.st), set(s.lazy), set(s.soft)))
                o.append(f'if (to == 0x{t:X}) {{ {s.goto(t, f.at[a][0] if t in f.inside else d0, a)} }}')
            more = rubbish(f.writes & ~p.matter(a) & ~STAYS & ~1) if DOUBT else ''
            o.append(f'{s.back(d0)}{more}return to; }}'); return
        if op in IND:
            if a + 4 in f.inside and op != 'bi': s.edge(a, a + 4)
            s.commit(); go = f's{i.a} & 0x3FFFC'; out = s.back(d0)
            if DOUBT and p.closely and i.a in p.link[f.me]: out += rubbish(f.writes & ~p.matter(a) & ~STAYS & ~1)
            jump = f'{inter}{out}return ' + (f'spu_interrupt(c, {go}, true);' if on else f'{go};') if i.a in p.link[f.me] else f'{inter}pc = {go}; {out}' + ('if ((n = spu_interrupt(c, pc, true)) != pc) return n; ' if on else '') + 'goto J;'
            o.append(jump if op == 'bi' else f'if ({WORD[PLAIN[op]] % i.t}) {{ {jump} }}')
            if op != 'bi': s.on(a, a + 4)
            return
        if op == 'iret': s.commit(); o.append(f'{inter}{s.back(d0)}return spu_interrupt(c, c.srr0, true);' if on else f'{inter}{s.back(d0)}return c.srr0;'); return
        if op in ('stop', 'stopd'): s.commit(); o.append(f'{s.back(d0)}return spu_stop(c, ls, {i.i if op == "stop" else 0x3FFF}, {N});'); return
        if op in HALT: s.commit(); s.cv(i.a, i.b); o.append(f'if (spu::{op}({r(i.a)}, {r(i.b) if HALT[op] == "b" else i.i})) {{ {s.back(d0)}return spu_stop(c, ls, 0x10000, {P}); }}'); return
        if op in ('sync', 'dsync', 'fscrwr'): s.commit(); s.cv(i.a); o.append(insn_text(i, P, r)); return
        if op in ('rdch', 'wrch', 'rchcnt'):
            s.commit()
            if op == 'wrch': s.cv(i.t); o.append(f'spu::wrch(c, ls, {P}, {i.a}, spu::word0(s{i.t}));')
            else: s.set(i.t, facts.after(op, 0, *[facts.NONE] * 4), f'spu::{op}(c, ls, {P}, {i.a})')
            if op != 'rchcnt': o.append(f'if (c.int_enabled) [[unlikely]] if ((n = spu_interrupt(c, {N}, false)) != {N}) {s.out(d1 & f.la[a])}')
            return
        at = {'d': f's{i.a} + {i.i * 16}', 'x': f's{i.a} + s{i.b}', 'a': f'{i.i} * 4', 'r': f'{P} + {i.i} * 4'}[op[-1]] if op[:3] in ('lqd', 'lqx', 'lqa', 'lqr', 'stq') else ''
        if op[:2] == 'st': s.commit(); s.cv(i.t); o.append(f'spu::store(ls, {at}, {s.opaque(i.t)});'); return
        if a in p.quads: s.differs(a, f'_mm_xor_si128(spu::load(ls, {at}), {quad(p.quads[a])})'); s.set(i.t, facts.const(p.quads[a]), ''); return
        if op[:2] == 'lq': s.set(i.t, facts.NONE, f'spu::load(ls, {at})'); return
        s.plain(a, i)
    def doubt(s, a, P):
        f = s.f; i = s.p.ins[a]; t = target(a, i) if i.op != 'bisl' else None; m = (s.p.kept[s.p.owner[t]] if t in s.p.table else ALL) & f.stays(a) & f.la[a] & (f.at[a][0] & f.step[a][0] | ~f.at[a][0]) & f.callee(a)[1]
        return ''.join(f' SPU_STAYS({P}, {r}, {f"spu::canon(r{r})" if s.get(r)[4] == 1 else s.v(r)})' for r in regs(m))
    def plain(s, a, i):
        s.o.append(sizes(s.p, a, i)); s.simple(a, i)
        if i.op == 'fi': s.o.append(f'SPU_SIZE("{s.p.name}", 0x{a:X}, {i.t}, r{i.t})')
        if i.op in SUM: s.o.append(f'SPU_SIZE("{s.p.name}", 0x{a:X}, 128, r{i.t})')
    def simple(s, a, i):
        if i.op == 'shufb' and facts.known(s.get(i.c)) and facts.words(s.get(i.c)[1]): s.seen[a] = s.get(i.c)[1]
        if i.op in ('shlqbyi', 'rotqbyi') and i.i and not i.i & 3 and i.i & 15: s.seen[a] = 0
        for x in s.p.moves.get(a, ()):
            if (a, x) in s.whom and s.get(x)[3] is None and not facts.known(s.get(x)): s.look(a, x, s.whom[a, x])
        op = i.op; g = s.get; name = NAMES.get(op, op); r = (s.opaque if all(x in s.soft for x in regs(uses(i))) else s.v) if op in HOST else lambda n: quad(g(n)[1]) if facts.known(g(n)) else s.v(n); quick = None; free = False; F = lambda: (g(i.a), g(i.b), g(i.c), g(i.t))
        if op in SUM and a not in s.p.rare:
            rs = s.regs_of(i, SUM[op]); odd = any(facts.known(g(x)) and g(x)[3] is None for x in rs)
            if not odd:
                text = insn_text(i, '', r).split(' = ', 1)[1][:-1].replace('spu::', 'spu::quick::', 1); e = s.p.big(a)
                for x in rs:
                    if g(x)[3] is None and not e: s.look(a, x, s.p.limit(a, x))
                def most(): e = [g(x)[3] for x in rs]; return max(e) + 1 if op in ('fa', 'fs') else e[0] + e[1] if op == 'fm' else max(e[0] + e[1], e[2]) + 1
                if e and (any(g(x)[3] is None for x in rs) or most() > FINITE): s.begin(a); s.set(i.t, (0, 0, 0, None, 1), text); s.look(a, i.t, e); return
                while most() > FINITE:
                    x = max(rs, key=lambda x: g(x)[3] - s.p.limit(a, x))
                    if g(x)[3] <= s.p.limit(a, x): break            # too large as a rule: the exact form
                    s.look(a, x, s.p.limit(a, x))
                else: return s.set(i.t, (0, 0, 0, max(most(), facts.ZERO), 1), text)
        if op in ORDER and a not in s.p.rare:
            rs = s.regs_of(i, ORDER[op]); odd = any(facts.known(g(x)) and g(x)[3] is None for x in rs) or op in ('cflts', 'cfltu') and not 46 <= i.i <= 173
            if not odd:
                for x in rs:
                    if g(x)[3] is None: s.look(a, x, s.p.limit(a, x))
                form = 'spu::quick::' + (op + '_small' if op in ('cflts', 'cfltu') and g(i.a)[3] + 173 - i.i <= 31 else op)
                return s.set(i.t, facts.after(op, i.i, *F()), insn_text(i, '', r).split(' = ', 1)[1][:-1].replace(f'spu::{op}', form, 1))
        if op in ('csflt', 'cuflt') and 29 <= i.i <= 155: quick = 'csflt' if op == 'csflt' or g(i.a)[0] >> 127 & g(i.a)[0] >> 95 & g(i.a)[0] >> 63 & g(i.a)[0] >> 31 & 1 else 'cuflt'
        if op == 'fi' and a not in s.p.rare and s.est.get(i.b, ('', 0))[1] == i.a and i.t != i.b:   # the estimate of i.a, which has not changed since
            x = g(i.a)
            if x[3] is None or x[3] > 125: s.look(a, i.a, min(s.p.limit(a, i.a), 125))
            form = s.est[i.b][0]; s.begin(a); s.set(i.t, (0, 0, 0, None, 2), f'spu::quick::{form}_fi({r(i.a)})', soft=i.a in s.soft or facts.known(x)); s.look(a, i.t, min(s.p.limit(a, i.t), 60)); return
        k = g(i.c)
        if a in s.slim and g(i.a)[4] != 1 and i.i:
            fact = facts.after(op, i.i, *F())
            if not facts.known(fact):
                if s.open and i.t in s.held and not s.held[i.t][0]: s.keep(i.t)
                s.est = {b: x for b, x in s.est.items() if b != i.t and x[1] != i.t}
                if i.t != i.a: s.o.append(f'r{i.t} = r{i.a};')
                s.o.append(f's{i.t} = spu::ai(s{i.a}, {i.i});'); s.st[i.t] = fact; s.lazy.add(i.t); s.soft.add(i.t) if i.a in s.soft else s.soft.discard(i.t)
                if fact == facts.NONE: del s.st[i.t]
                return
        if op == 'selb' and k[2]: quick = 'selb'; free = k[2] == 4 and all(g(x)[3] is not None and g(x)[4] for x in (i.a, i.b)) and i.c not in (i.a, i.b)
        if op == 'shufb':
            top = facts.bytes16(128)
            if k[0] & top == top: quick = 'shufb_low'
            elif (k[0] | k[1]) & top == top and k[1] & top & ~(k[0] << 1) == 0: quick = 'shufb'   # some bytes are zero whatever the operands are
            w = facts.words(k[1]) if facts.known(k) else None
            if w: free = all(g((i.a, i.b)[x])[4] for x in set(w) if x is not None)
        if op in ('shlqbyi', 'rotqbyi', 'rotqmbyi') and not i.i & 3: free = True
        if op in ('and', 'andc') and g(i.b)[2] == 4: free = True
        if op in ('and', 'andc') and facts.known(g(i.b)) and g(i.b)[1 if op == 'and' else 0] & facts.four(0x7F800000) == facts.four(0x7F800000): free = True
        if free and op == 'and' and g(i.b)[4] == 1: free = False
        if op in ('frest', 'frsqest') and g(i.a)[4] == 1: s.set(i.t, facts.after(op, i.i, *F()), f'spu::{op}(spu::canon(r{i.a}))'); s.est.update({i.t: (op[1:], i.a)} if i.t != i.a else {}); return   # most of the time only `fi` wants it, which does without
        if not free: s.cv(*regs(uses(i)))
        if op in FIRST: # by name, the same register may also be the other operand
            j = {'a': r(i.a), 'b': r(i.b), **{x: f'spu::word0(s{dict(a=i.a, b=i.b)[x]})' for x in FIRST[op]}}
            text = f"spu::{name}({', '.join(j[x] if x in j else str(i.i) for x in SIG[op])})"
        else: text = insn_text(i, '', r).split(' = ', 1)[1][:-1]
        fact = facts.after(op, i.i, *F())
        if free and not fact[4] and any(g(x)[4] == 1 for x in regs(uses(i))): s.cv(*regs(uses(i))); fact = facts.after(op, i.i, *F())
        if quick: text = text.replace(f'spu::{op}(', f'spu::quick::{quick}(', 1)
        if op == 'shufb' and facts.known(k) and k[1] & facts.bytes16(128):
            m, n, c = facts.picks(k[1]); none = facts.bytes16(128); text = 'spu::zero()' if m == n == none else f'spu::quick::pick({r(i.a)}, {quad(m)})' if n == none else f'spu::quick::pick({r(i.b)}, {quad(n)})' if m == none else f'spu::quick::pick({r(i.a)}, {r(i.b)}, {quad(m)}, {quad(n)})'
            if c: text = f'spu::or_({text}, {quad(c)})'
        word = None
        if op in ALONE: word = insn_text(i, '', lambda n: f's{n}').split(' = ', 1)[1][:-1]
        elif op in ('shlqbyi', 'rotqbyi') and not i.i or op == 'or' and i.a == i.b: word = f's{i.a}'
        elif op in ('il', 'ila', 'ilhu', 'ilh'): word = f'0x{fact[1] >> 96:X}'
        clear = lambda x: x not in s.soft and not facts.known(g(x))
        if op == 'shufb' and facts.known(k): opaque = all(clear((i.a, i.b)[m >> 4 & 1]) for m in k[1].to_bytes(16, 'big') if m < 128)
        else: opaque = op in HOST or op in KEEPS and clear(i.a) or op == 'selb' and clear(i.a) and clear(i.b)
        s.set(i.t, fact, text, word, soft=not opaque)
        if op in ('frest', 'frsqest') and i.t != i.a: s.est[i.t] = op[1:], i.a

    def text(s):
        p = s.p; f = s.f; B = s.B; used = 0; o = []; s.outs = {}; s.again = set(); s.n = 0
        for b in f.blocks:
            t = s.block(b[0])
            for to, st, lazy, soft in s.leave:                                  # the proof that what a block counts on is so
                assert all(r in s.soft_in[to] or not f.live[to] >> r & 1 for r in soft), (p.name, hex(b[0]), hex(to), 'soft')
                assert all(r in s.lazy_in[to] or not f.live[to] >> r & 1 for r in lazy), (p.name, hex(b[0]), hex(to), 'lazy')
                for r, x in s.assume[to].items(): assert not f.live[to] >> r & 1 or facts.implies(st.get(r, facts.NONE), x), (p.name, hex(b[0]), hex(to), r, st.get(r), x)
            for a in b: used |= uses(p.ins[a]) | (1 << p.ins[a].t if p.ins[a].op in SETS else 0)
            o.append(f'L{b[0]:X}: {{ SPU_HIT("{p.name}", 0x{b[0]:X}, {len(b)}, 0)\n{t}\n}}')
        for b in f.blocks: used |= f.live[b[0]]
        for x in f.step.values(): used |= x[0] | x[1] | x[2]
        rows = []; needs = []; todo = list(f.enter); done = set()
        while todo:
            a = todo.pop(0); done.add(a); x = {r: y for r, y in s.assume[a].items() if f.live[a] >> r & 1}; check = ''
            if a in s.free:
                w = [f'spu::large(spu::size(c.r[{r}]), {y[3]})' for r, y in x.items()]
                if w: check = ''.join(f'SPU_LOOK("{p.name}", {sites(s.who[a][r])}, {r}, c.r[{r}], {y[3]}) ' for r, y in x.items()) + f'if (spu::any({functools.reduce(lambda v, y: f"_mm_or_si128({v}, {y})", w)})) goto slow; '
            elif x: needs.append(f'static constexpr spu::Need N{a:X}[] = {{ {", ".join(need(r, y) for r, y in x.items())} }};'); check = f'if (!spu::holds(c, N{a:X})) goto slow; '
            if check: s.again.add(a)
            if a in p.whole: check = f'if ({p.whole[a]} && (n = {p.whole[a]}(c, ls))) ' + (f'{{ if (n == (spu::w0(c.r[0]) & 0x3FFFC)) return n; [[clang::musttail]] return spu_jump_{p.name}(c, ls, n); }} ' if p.whole[a] in JUMPS else 'return n; ') + check
            rows.append(f'case 0x{a:X}: {check}{fetch(f.live[a], {r: y[1] for r, y in x.items() if facts.known(y)})}goto L{a:X};')
            if s.again and not todo: todo = sorted(s.heads - done)
        for t, name in s.outs.items(): o.append(f'{name}: {t}return n;')
        head = [f"SPU_FN({p.name}_{f.me:05X}) {{"]
        if p.pic: head.append('const u32 B = c.bias;')
        head.append('[[maybe_unused]] u32 n;' + (' V ' + ', '.join(f'r{r}' for r in regs(used)) + ';\n[[maybe_unused]] u32 ' + ', '.join(f's{r}' for r in regs(used)) + ';' if used else '')); head += needs
        if len(rows) == 1 and not f.jumps and f.enter == [f.me]: head.append(rows[0].split(': ', 1)[1])
        else:
            head.append(f"{'J: ' if f.jumps else ''}switch (pc{' - B' if p.pic else ''}) {{\n" + '\n'.join(rows) + '\ndefault: break; }')
            head.append(f"[[clang::musttail]] return spu_jump_{p.name}(c, ls, pc);")
        if s.again: o.append(f'slow: SPU_COUNT(k_{p.name}, pc) [[clang::musttail]] return {p.name}_{f.me:05X}x(c, ls, pc);'); s.resume = s.again
        return '\n'.join(head + o + ['}'])
def sizes(p, a, i): return ''.join(f'SPU_SIZE("{p.name}", 0x{a:X}, {x}, r{x}) ' for x in sorted({{'a': i.a, 'b': i.b, 'k': i.c}[y] for y in SUM.get(i.op) or ORDER.get(i.op) or ('a' if i.op == 'fi' else '')} | set(p.moves.get(a, ()))))
def sites(who): return '"' + ' '.join(f'{a:X}' for a in sorted(who)) + '"'
def fetch(m, known={}): return ''.join(f'r{r} = spu::hidden({quad(known[r])}); s{r} = 0x{known[r] >> 96:X}; ' if r in known else f'r{r} = c.r[{r}]; s{r} = spu::w0(r{r}); ' for r in regs(m))
def need(r, y): h = lambda x: f'{{0x{x & (1 << 64) - 1:X}, 0x{x >> 64:X}}}'; return f'{{{r}, {y[2]}, {int(y[4] > 0)}, {y[3] if y[3] is not None else 200}, {h(y[0])}, {h(y[1])}}}'

def section_ranges(b):
    h = struct.unpack('>HHIIIIIHHHHHH', b[16:52]); sh = [struct.unpack('>10I', b[h[5] + 40 * k:h[5] + 40 * k + 40]) for k in range(h[11])]
    return [(x[3], x[3] + x[5]) for x in sh if x[2] & 4 and x[1] == 1 and x[5]]

def interpreter():
    """One switch per opcode width, longest prefix last: the same functions as translated code, with operands from the word."""
    o = ['// Generated by tools/spu/translate.py: interprets one instruction', '#include <tmx/spu.h>', 'namespace tmx {', 'using namespace spu;',
         'u32 spu_step(Spu& c, u8* ls, u32 pc) {', 'const u32 w = (u32)ld32(ls + pc), next = (pc + 4) & 0x3FFFC; u32 t = w & 127, a = w >> 7 & 127, b = w >> 14 & 127, k = 0; s32 i = 0; [[maybe_unused]] const u32 de = b & 0x30;', '(void)a; (void)b;']
    def body(op, how):
        cond = {k: v.replace('spu::', '') % 'c.r[t]' for k, v in COND.items()}; rel = '(pc + i * 4) & 0x3FFFC'
        if op in UNKNOWN: return f'spu_bad(c, pc, "{op}");'
        if op == 'br': return f'return {rel};'
        if op == 'bra': return 'return i * 4 & 0x3FFFC;'
        if op in cond: return f'return {cond[op]} ? {rel} : next;'
        if op == 'brsl': return f'c.r[t] = word0(next); return {rel};'
        if op == 'brasl': return 'c.r[t] = word0(next); return i * 4 & 0x3FFFC;'
        if op == 'bi': return 'interrupts(c, de); return go(c.r[a]);'
        if op == 'bisl': return '{ u32 to = go(c.r[a]); c.r[t] = word0(next); interrupts(c, de); return to; }'
        if op in PLAIN: return f'if ({cond[PLAIN[op]]}) {{ interrupts(c, de); return go(c.r[a]); }} return next;'
        if op == 'iret': return 'interrupts(c, de); return c.srr0;'
        if op == 'stop': return 'return spu_stop(c, ls, w & 0x3FFF, next);'
        if op == 'stopd': return 'return spu_stop(c, ls, 0x3FFF, next);'
        if op in HALT: return f'return {op}(c.r[a], {"c.r[b]" if HALT[op] == "b" else "i"}) ? spu_stop(c, ls, 0x10000, pc) : next;'
        return text(op, 'c.r[t]', 'a' if op in ('rdch', 'rchcnt', 'wrch') else 'c.r[a]', 'c.r[b]', 'c.r[k]', 'i', 'pc', '') + ' return next;'
    sign = lambda n: f'(s32)(w << {32 - 7 - n if n == 16 else 32 - 14 - n}) >> {32 - n}'
    for table, shift, setup in ((RRR, 28, 't = w >> 21 & 127; k = w & 127;'), (RI18, 25, 'a = b = 0; i = w >> 7 & 0x3FFFF;'), (RI10, 24, 'b = 0; i = (s32)(w << 8) >> 22;'), (RI16, 23, 'a = b = 0; i = (s32)(w << 9) >> 16;'),
                                (RI8, 22, 'b = 0; i = w >> 14 & 255;'), (RI7, 21, 'i = (s32)(w << 11) >> 25; b = 0;'), (RR, 21, 'i = w >> 14 & 127;')):
        o.append(f'switch (w >> {shift}) {{'); 
        for v, op in table.items(): o.append(f'case 0x{v:X}: {setup} {body(op, table)}')
        o.append('default: break; }')
    o += ['spu_bad(c, pc, "not an instruction");', '}', '}']; return '\n'.join(o) + '\n'

def write(path, text):  # leaves equal files alone, so that only what changed is compiled again
    if not path.exists() or path.read_text(encoding='utf8') != text: path.write_text(text, encoding='utf8', newline='\n')

def one_program(job):
    n, d, p, out = job; s = Program(n, p, d); funcs, slow = s.emit(); names = sorted({s.owner[a] for a in s.code}); made = []
    def put(name, text): write(out / name, text); made.append(name)
    def files(funcs, tail):
        parts = [[]]; size = 0
        for n, text in funcs:
            if size > 5000: parts.append([]); size = 0
            parts[-1].append(text); size += n
        for k, part in enumerate(parts): put(f'{s.name}{tail}{k}.cpp', f'#include "{s.name}.h"\nnamespace SPU_ISA {{\n' + '\n\n'.join(part) + '\n}\n')
    put(f'{s.name}.h', f'// Generated by tools/spu/translate.py from {s.p["image"]}\n#pragma once\n#include <tmx/spu.h>\nusing namespace tmx;\nnamespace SPU_ISA {{\nextern const SpuProgram k_{s.name}; SpuFn spu_jump_{s.name};\n' + '\n'.join(f'SPU_FN({s.name}_{n:05X}); SPU_FN({s.name}_{n:05X}x);' for n in names) + '\n}\n')
    files(funcs, '_'); files(slow, 'x_')
    s.lo, s.hi = min(s.code), max(s.code) + 4; runs = []; file = next((l['file'] + s.lo - l['at'] for l in s.p.get('loads', []) if l['at'] <= s.lo < l['at'] + l['bytes']), s.lo - (0xA00 if s.kind == 2 else 0))
    for a in sorted(s.code):                                         # pieces of code; data between them may be overwritten without harm
        if runs and a - runs[-1][1] <= 16: runs[-1][1] = a + 4       # up to 3 words between: padding
        else: runs.append([a, a + 4])
    rows = [f'{s.name}_{s.table[a]:05X}' if a in s.table else '0' for a in range(s.lo, s.hi, 4)]
    t = f'#include "{s.name}.h"\nnamespace SPU_ISA {{\nstatic SpuFn* const table[] = {{\n' + '\n'.join(', '.join(rows[k:k + 16]) + ',' for k in range(0, len(rows), 16)) + '\n};\nstatic const u32 runs[][2] = { ' + ', '.join(f'{{0x{a:X}, 0x{b:X}}}' for a, b in runs) + ' };\n'
    kept = [(f, m) for f, m in sorted(s.kept.items()) if m != ALL]
    if kept: t += 'static const SpuKept kept[] = { ' + ', '.join(f'{{0x{f:X}, {{0x{m & (1 << 64) - 1:X}, 0x{m >> 64:X}}}}}' for f, m in kept) + ' };\n'
    if s.repairs: t += 'static const SpuRepair repairs[] = { ' + ', '.join(f'{{0x{a:X}, 0x{x:08X}, 0x{y:08X}}}' for a, x, y in s.repairs) + ' };\n'
    # Segments with code that do not stand side by side in the file as in local store. One that another segment hides (overlays share a place, and only the last is translated) is left out: its code must not be taken for this
    parts = [] if s.pic else [l for l in s.p.get('loads', []) if l['code'] and l['bytes'] and any(l['at'] <= a < l['at'] + l['bytes'] for a in s.code)]; old = {a: x for (image, _, a), (x, _) in REPAIRS.items() if image == s.p['image']}
    if len({l['at'] - l['file'] for l in parts}) > 1: b = (d / s.p['image']).read_bytes(); parts = [l for l in parts if all(struct.unpack_from('>I', b, l['file'] + a - l['at'])[0] == old.get(a, s.mem[a]) for a in s.code if l['at'] <= a < l['at'] + l['bytes'])]
    else: parts = []
    if parts: t += 'static const SpuPart parts[] = { ' + ', '.join(f'{{0x{l["at"]:X}, 0x{l["file"]:X}, 0x{l["bytes"]:X}}}' for l in parts) + ' };\n'
    t += f'extern const SpuProgram k_{s.name} = {{ "{s.p["image"][:-4]}", {s.kind}, 0x{s.lo:X}, 0x{s.hi:X}, 0x{s.entry:X}, {str(s.pic).lower()}, 0x{s.p["va"]:X}, 0x{s.p["size"]:X}, table, 0x{file:X}, {len(runs)}, runs, {len(kept)}, {"kept" if kept else "nullptr"}{f', {len(s.repairs)}, repairs' if s.repairs else ', 0, nullptr' if parts else ''}{f', {len(parts)}, parts' if parts else ''} }};\n'
    t += f'// a computed jump that stays in the program: whoever can be entered there takes over\nSPU_FN(spu_jump_{s.name}) {{ SpuFn* f = spu_find(k_{s.name}, {"c.bias" if s.pic else 0}, pc); if (!f) return pc; [[clang::musttail]] return f(c, ls, pc); }}\n}}\n'; put(f'{s.name}_table.cpp', t)
    big = max(n for n, _ in funcs); missed = sum(1 for a, w in s.mem.items() if w == 0x35000000 and a not in s.code)
    refused = [f'{s.ins[a].op} at {a:X}' for a in sorted(s.code) if s.ins[a].op in UNKNOWN]; away = [f'{a:X} -> {target(a, s.ins[a]):X}' for a in sorted(s.code) if s.ins[a].op in BRANCH and target(a, s.ins[a]) not in s.mem]
    left = (f'\n    not translated: {len(refused)} instructions: ' + ', '.join(refused[:8]) if refused else '') + (f'\n    {len(away)} jumps out of the image: ' + ', '.join(away[:8]) if away else '')
    return s.name, made, (s.count, s.nfuncs, len(s.table), len(slow)), f'{s.p["image"]:24} {s.count:6} instructions {s.nfuncs:5} functions, largest {big:6}, {len(s.table):5} entries, {missed} returns not reached{left}'
def main():
    global KNOWN, HOOKS, REPAIRS, FUNCTIONS, SKIPS, JUMPS, ALSO, CLOSELY; a = sys.argv[1:]; programs = 1
    if '--sizes' in a: i = a.index('--sizes'); os.environ['TMX_SIZES'] = str(Path(a[i + 1]).resolve(strict=True)); del a[i:i + 2]; KNOWN = read_sizes()      # by the environment: the other processes read it too
    if '--natives' in a: i = a.index('--natives'); os.environ['TMX_NATIVES'] = str(Path(a[i + 1]).resolve(strict=True)); del a[i:i + 2]; HOOKS = read_natives(); FUNCTIONS, SKIPS, JUMPS, ALSO, CLOSELY = read_pieces()
    if '--repairs' in a: i = a.index('--repairs'); os.environ['TMX_REPAIRS'] = str(Path(a[i + 1]).resolve(strict=True)); del a[i:i + 2]; REPAIRS = read_repairs()
    if '--programs' in a: i = a.index('--programs'); programs = int(a[i + 1]); del a[i:i + 2]      # the first N folders belong to N programs of the game, of which one runs at a time; the others to the libraries
    *dirs, out = map(Path, a); out.mkdir(parents=True, exist_ok=True); made = set(); jobs = [(n, d, p, out) for n, (d, p) in enumerate((d, p) for d in dirs for p in json.load(open(d / 'index.json'))['programs'])]
    with concurrent.futures.ProcessPoolExecutor(min(8, os.cpu_count())) as ex: progs = list(ex.map(one_program, jobs))
    every = {**HOOKS, **SKIPS, **{k: (f,) for k, f in FUNCTIONS.items()}}; asked = {h[0] for h in every.values()}; seen = {h[0] for d in dirs for p in json.load(open(d / 'index.json'))['programs'] for (image, _, _), h in every.items() if image == p['image']}
    if asked - seen: sys.exit(f'native loops for programs that are not there: {" ".join(sorted(asked - seen))}')
    if gone := {k[0] for k in REPAIRS} - {j[2]['image'] for j in jobs}: sys.exit(f'repairs for programs that are not there: {" ".join(sorted(gone))}')
    names = [p[0] for p in progs]; reach = [p[3] for p in progs]
    for p in progs: made |= set(p[1])
    total = [sum(p[2][k] for p in progs) for k in range(4)]
    write(out / 'spu_step.cpp', interpreter()); made.add('spu_step.cpp')
    each = [sum(1 for j in jobs if j[1] == d) for d in dirs]; many = f"extern const u32 kSpuOf[] = {{ {', '.join(map(str, each[:programs]))} }};      // how many of them belong to each program of the game; the rest to the libraries\n" if programs > 1 else ''
    decl = '\n'.join(f'extern const SpuProgram k_{x};' for x in names)
    write(out / 'spu_programs.cpp', f"""#include <tmx/spu.h>
#include <cstdlib>
using namespace tmx;
namespace narrow {{
{decl}
}}
#ifndef TMX_SPU_ONLY_NARROW
namespace wide {{
{decl}
}}
static bool can_wide() {{ return spu_can_wide() && !getenv("TMX_SPU_NARROW"); }}   // TMX_SPU_NARROW=1: the other build all the same
static const SpuProgram* pick(const SpuProgram& n, const SpuProgram& w) {{ static const bool yes = can_wide(); return yes ? &w : &n; }}
#define P(x) pick(narrow::x, wide::x)
#else
#define P(x) &narrow::x
#endif
namespace tmx {{
extern const SpuProgram* const kSpuList[] = {{ {', '.join(f'P(k_{x})' for x in names)} }};
extern const u32 kSpuProgramCount = {len(progs)};
{many}}}
"""); made.add('spu_programs.cpp')
    for f in out.iterdir():
        if f.name not in made and f.suffix in ('.cpp', '.h'): f.unlink()   # its own files of an earlier run
    print('\n'.join(reach)); print(f"{len(progs)} programs, {total[0]:,} instructions, {total[1]:,} functions, {total[3]:,} of them with a plain version, {total[2]:,} entries, {len(made)} files")
if __name__ == '__main__': main()
