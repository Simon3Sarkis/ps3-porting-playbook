"""The search for SPU programs (tools/scan/spu_programs.py) on made-up executables: python tests/scan/spu_programs_test.py [spu_programs.py]        no game, a few seconds
0, 1 and 3 policy modules, ELF files, jobs, and everything that is not known: it must be found with its place, and nothing may stop because of it."""
import json, struct, subprocess, sys, tempfile
from pathlib import Path
TOOL = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path(__file__).resolve().parents[2] / 'tools/scan/spu_programs.py'; bad = 0
def say(ok, what): global bad; bad += not ok; print('ok  ' if ok else 'BAD ', what)
W = lambda *x: struct.pack(f'>{len(x)}I', *x); RETURN = 0x35000000
ila = lambda t, x: 0x42000000 | x << 7 | t; lqa = lambda t, at: 0x30800000 | (at >> 2) << 7 | t; stqa = lambda t, at: 0x20800000 | (at >> 2) << 7 | t
def sign(n): return W(*(ila(2, 0x100 + 7 * n + k) for k in range(4)))
def module(n, words=60): return sign(n) + W(lqa(3, 0x1C0), lqa(4, 0x1D0), *[0x40200000] * words, RETURN)
def job(version=b'13', magic=0xA5A5A5A5, info=True, n=9):
    b = sign(n) + W(*[0x40200000] * 4, magic, 0, 0, 0) + b'JOBCRT Ver' + version + W(0x140, 0x100, 0, 0, 1, 2, 3, 4, 5); b += bytes(0x100 - len(b)) + W(RETURN) + bytes(12)
    return b + (b'%SPURS JOB INFO%' + bytes(16) if info else bytes(32))
def elf(name=b'made/up.elf', cut=False):
    body = sign(5) + W(RETURN); note = bytes(20) + name + b'\0'; names = b'\0.note.spu_name\0'; at = 0x80; n = at + len(body); s = n + len(note); h = s + len(names) + 3 & ~3
    b = b'\x7fELF\1\2\1' + bytes(9) + struct.pack('>HHIIIIIHHHHHH', 2, 23, 1, 0x3000, 0x34, h, 0, 0x34, 32, 1, 40, 3, 2) + W(1, at, 0x3000, 0x3000, len(body), len(body), 5, 16)
    b += bytes(at - len(b)) + body + note + names; b += bytes(h - len(b)) + bytes(40) + W(1, 7, 0, 0, n, len(note), 0, 0, 1, 0) + W(0, 3, 0, 0, s, len(names), 0, 0, 1, 0)
    return b[:28] + W(0x7FFFFF00) + b[32:0x60] if cut else b      # cut: its table lies outside of the file
def program(things, pointers=(), note=False):
    """things: bytes, each on a boundary of 128 behind the PPU's code. pointers: which of them the data names. Returns the file and where each thing stands"""
    code = 0x200; b = bytearray(0x400) + W(*[RETURN] * 0x40); b[code:code + 4] = b'\x4e\x80\x00\x20'; end = len(b)      # what looks like SPU returns inside the PPU's code is none
    at = []
    for x in things: b += bytes(-len(b) % 128); at.append(len(b)); b += x
    b += bytes(-len(b) % 128); mark = len(b)
    if note: b += bytes(0x40)
    first = len(b); b += bytes(-len(b) % 0x1000); second = len(b); b += W(*(0x10000 + at[k] for k in pointers), 0x12345678); two = len(b); sh = len(b) + 7 & ~7; b += bytes(sh - len(b)) + bytes(64) + struct.pack('>IIQQQQIIQQ', 0, 1, 6, 0x10000 + code, code, end - code, 0, 0, 4, 0)
    seg = [(1, 5, 0, 0x10000, 0, first, first, 0x10000), (1, 6, second, 0x900000, 0, two - second, two - second, 0x10000), (0x60000001, 4, mark if note else 0, 0x10000 + mark if note else 0, 0, 0x28 if note else 0, 0, 8)]
    b[:64] = b'\x7fELF\2\2\1' + bytes(9) + struct.pack('>HHIQQQIHHHHHH', 2, 21, 1, 0x900000, 64, sh, 0, 64, 56, len(seg), 64, 2, 0); b[64:64 + 56 * len(seg)] = b''.join(struct.pack('>IIQQQQQQ', *s) for s in seg)
    return bytes(b), at
def run(what, things, want, odd=(), pointers=(), note=False, sizes=None):
    d, at = program(things, pointers, note)
    with tempfile.TemporaryDirectory() as T:
        (Path(T) / 'x.elf').write_bytes(d); r = subprocess.run([sys.executable, '-I', '-B', str(TOOL), str(Path(T) / 'x.elf'), str(Path(T) / 'o')], capture_output=True, text=True); text = r.stdout + r.stderr
        if r.returncode: say(False, f'{what}: stopped: {text.strip()[-200:]}'); return
        j = json.loads((Path(T) / 'o/index.json').read_text()); got = [(p['kind'], p['file'], p['va']) for p in j['programs']]; files = all((Path(T) / 'o' / p['image']).read_bytes() == d[p['file']:p['file'] + p['size']] for p in j['programs'])
    expect = [(k, at[i], 0x10000 + at[i]) for k, i in want]; strange = [(u['file'], u['va']) for u in j.get('unknown', [])]; exp_odd = [(at[i], 0x10000 + at[i]) for i in odd]
    say(got == expect and files, f"{what}: {', '.join(k for k, _ in want) or 'no program'}" + ('' if got == expect else f'   but {got}'))
    say(strange == exp_odd and ('unknown' in j) == bool(odd) and all(f'file {x:08X}, address {y:08X}' in text for x, y in exp_odd), f'   {len(odd) or "nothing"} unknown, with the place' + ('' if strange == exp_odd else f'   but {strange}'))
    for i, size in (sizes or {}).items(): p = next((p for p in j['programs'] if p['file'] == at[i]), None); say(p and p['size'] == size, f'   the size of number {i} is {size:X}' + ('' if p and p['size'] == size else f"   but {p['size'] if p else 0:X}"))
    return j, at
whole = lambda b: len(b) + (-len(b) % 128)
E, J, M = elf(), job(), module(1)
run('nothing at all', [], [])
run('no policy module', [E, J], [('elf', 0), ('job', 1)], sizes={0: len(E), 1: len(J)})
run('one', [E, J, M], [('elf', 0), ('job', 1), ('policy', 2)], pointers=[2], note=True, sizes={2: whole(M)})
run('one without a pointer, a signature inside', [E, M, sign(8) + W(0, 0, 0, 0)], [('elf', 0), ('policy', 1)], sizes={1: whole(M) + 128})
run('three, only one behind the ELF file', [M, E, module(2, 90), module(3)], [('policy', 0), ('elf', 1), ('policy', 2), ('policy', 3)], pointers=[0, 2, 3], sizes={0: whole(M), 2: whole(module(2, 90))})
raw = sign(4) + W(0x9D0, 0xE40, 0, 0x40, *[0x40200000] * 30, RETURN); half = sign(6) + W(lqa(3, 0x1C0), stqa(4, 0x1D0), RETURN)
run('raw images of another kind', [raw, M, half], [('policy', 1)], odd=[0, 2], pointers=[0, 1, 2])
run('jobs of another kind', [job(b'14'), J, job(magic=1), job(info=False), E], [('job', 1), ('elf', 4)], odd=[0, 2, 3])
# jobs of an early SDK, without a header: by their first words; a pointer with the length behind it gives the size only (program() puts the next pointer or 12345678 there, so the length is written afterwards)
NEXT = [0x4400A850, 0x32000080] * 2; OVER = [*NEXT[:3], 0x32000B80, *[0xA5A5A5A5] * 22]; PLAIN = [0x24FF4081, 0x1CF40081, 0x1C0C0081, 0x32000080]      # a branch to the next instruction, one over a filling, and an image that is no job, though its fourth word is such a branch
early = lambda n, start=NEXT, empty=0: sign(n) + W(*start, *[0x40200000] * (27 - len(start)), RETURN) + bytes(empty)
run('early jobs by their first words, both forms', [E, early(3), M, early(4), early(5, OVER)], [('elf', 0), ('job', 1), ('policy', 2), ('job', 3), ('job', 4)], pointers=[2], sizes={1: 0x80, 3: 0x80, 4: 0x80})
run('one that begins otherwise, without a length', [early(3, PLAIN), M], [('policy', 1)], odd=[0], pointers=[0, 1])
to = lambda word: [*NEXT[:3], word]; br = lambda words: 0x32000000 | (words & 0xFFFF) << 7
run('the last branch goes to the last word', [early(3, to(br(24)))], [('job', 0)])
run('it leaves the image, goes back, stays, or is another instruction', [early(3, to(br(25))), early(4, to(br(-1))), early(5, to(br(0))), early(6, to(0x33000080)), early(7, [0x4400A850, 0x32000100, *NEXT[2:]])], [], odd=[0, 1, 2, 3, 4])
run('   nor back, in an image of more than local store', [early(3, to(br(-1))) + bytes([7]) * 0x50000], [], odd=[0])
def lengths(what, size, want, start=NEXT, told=0):
    d, at = program([early(3, start, 0x380), M], [0]); k = d.index(W(0x10000 + at[0], 0x12345678)); d = d[:k + 4] + W(size) + d[k + 8:]
    with tempfile.TemporaryDirectory() as T:
        (Path(T) / 'x.elf').write_bytes(d); text = subprocess.run([sys.executable, '-I', '-B', str(TOOL), str(Path(T) / 'x.elf'), str(Path(T) / 'o')], capture_output=True, text=True).stdout; j = json.loads((Path(T) / 'o/index.json').read_text())
        say([(p['size'], p['header'][1]) for p in j['programs'] if p['kind'] == 'job'] == want and [u.get('length') for u in j.get('unknown', [])] == ([] if want else [told]) and ('with the length' in text) == bool(told) and (not told or f'with the length {told:X} behind it' in text), what)
lengths('an early job by its length, empty memory at its end', 0x400, [(0x400, 0x80)]); lengths('   the other form too', 0x400, [(0x400, 0x80)], OVER)
for size, how in (0x500, 'too long'), (0x100, 'far too short'), (0x3F8, 'odd'): lengths(f'   a length that is {how} is none: up to the last word that is not zero', size, [(0x80, 0x80)])
lengths('a pointer with a length makes no job: unknown, and the length is told', 0x400, [], PLAIN, 0x400); lengths('   one that is too long is not told', 0x500, [], PLAIN)
run('an ELF file that is not whole', [J, elf(cut=True)], [('job', 0)], odd=[1])
j, at = run('a return in the open', [E, bytes(64) + W(RETURN) + bytes(60), J], [('elf', 0), ('job', 2)]); say([(g['first'], g['count']) for g in j['returns_outside']] == [(at[1] + 64, 1)], '   listed with its place, and none out of the PPU code')
# modules: a header with the entry, the end and the place in local store
def by_manager(at=0x4000, entry=0x40, n=12, mark=0xC0DEC0DE): b = sign(7) + W(entry, 0x30 + 4 * n + 16, 0x100, 0x40, mark, 4, at, 4) + W(*[0x40200000] * (n - 1), RETURN); return b + bytes(-len(b) % 16)
def by_hand(text=0x90, entry=0x90, n=12): b = sign(9) + W(entry, text + 4 * n + 16, 0x100, text, 0, 0, 0xDEADDEAD, 0xDEADDEAD) + W(*[0x40200000] * (n - 1), RETURN); return b + bytes(-len(b) % 16)
j, at = run('modules of both forms, between others', [E, by_manager(), M, by_hand(), by_manager(0x7000, 0x34)], [('elf', 0), ('module', 1), ('policy', 2), ('module', 3), ('module', 4)], pointers=[1, 2, 3], sizes={1: len(by_manager()), 3: len(by_hand()), 4: len(by_manager())})
say([(p['entry'], p['loads'][0]['at']) for p in j['programs'] if p['kind'] == 'module'] == [(0x4040, 0x4000), (0x90, 0x60), (0x7034, 0x7000)], '   entry and place in local store')
with tempfile.TemporaryDirectory() as T:                                # one that stands on a boundary of 64 only
    d, at = program([M, bytes(64) + by_manager(), E]); (Path(T) / 'x.elf').write_bytes(d); subprocess.run([sys.executable, '-I', '-B', str(TOOL), str(Path(T) / 'x.elf'), str(Path(T) / 'o')], capture_output=True); p = json.loads((Path(T) / 'o/index.json').read_text())['programs']; say([(x['kind'], x['file']) for x in p] == [('policy', at[0]), ('module', at[1] + 64), ('elf', at[2])], 'a module on a boundary of 64 only')
def bare(x): return W(0xA2E622A1, 0x39882900, 0x979E54F, 0xA2E622A1) + x[16:]
run('modules by hand without a signature', [E, bare(by_hand()), M, bare(by_hand(0x230, 0x6A0, 0x140)), W(1, 2, 3, 4) + by_hand()[16:]], [('elf', 0), ('module', 1), ('policy', 2), ('module', 3)], pointers=[1, 2], sizes={1: len(by_hand())})
def endless(n=12): b = sign(9) + W(0x90, 0, 0, 0x90, 0, 0, 0xDEADDEAD, 0xDEADDEAD) + W(*[0x40200000] * (n - 1), RETURN); return b + bytes(-len(b) % 16)
run('a module that says no length, with much behind it', [M, endless(), bytes(range(1, 65)) * 2, bytes([7]) * 0x50000], [('policy', 0), ('module', 1)], pointers=[0, 1, 2, 3], sizes={1: len(endless())})
run('modules whose header makes no sense', [by_manager(at=0x3FFF0), by_manager(entry=0x1000), by_manager(entry=0x42), by_hand(text=0x91, entry=0x91), by_manager(mark=0xC0DEC0DF), M], [('policy', 5)], odd=[0, 1, 2, 3, 4], pointers=[0, 5])
start = lambda n: sign(n) + W(lqa(1, 0xCC8), 0x1C080082, 0x40800005, 0x24000082, 0x24004085, *[0x40200000] * 8, RETURN); plain = sign(3) + W(lqa(1, 0xCC8), 0x1C080082, 0x40800005, 0x24000083, RETURN)
run('policy modules by the way they begin', [start(1), M, start(2), plain], [('policy', 0), ('policy', 1), ('policy', 2)], odd=[3], pointers=[0, 1, 2, 3])
with tempfile.TemporaryDirectory() as T:
    (Path(T) / 'x').write_bytes(b'SCE\0' + bytes(200)); r = subprocess.run([sys.executable, '-I', '-B', str(TOOL), str(Path(T) / 'x'), str(Path(T) / 'o')], capture_output=True, text=True); say(r.returncode != 0 and 'encrypted' in r.stderr and not (Path(T) / 'o').exists(), 'an encrypted file is refused')
print('all right' if not bad else f'{bad} bad'); sys.exit(bad != 0)
