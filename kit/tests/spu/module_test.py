"""Modules of the SPU, raw images that are linked for a fixed place of local store (kind "module" of tools/scan/spu_programs.py), through the SPU translator: python tests/spu/module_test.py        no game; a compiler, some seconds
A module of our own is translated and run at its place; calls, a constant with an address in it, a jump through a table in its data. Then what the translator cannot do has to be counted and named."""
import json, struct, subprocess, sys, tempfile
from pathlib import Path
K = Path(__file__).resolve().parents[2]; sys.path[:0] = [str(K / 'tools'), str(K / 'tools/spu')]; import where; bad = 0; AT = 0x4000
def say(ok, what): global bad; bad += not ok; print('ok  ' if ok else 'BAD ', what)
ri16 = lambda op, t, i: op << 23 | (i & 0xFFFF) << 7 | t; ri10 = lambda op, t, a, i: op << 24 | (i & 0x3FF) << 14 | a << 7 | t; rr = lambda op, t, a, b=0: op << 21 | b << 14 | a << 7 | t; ila = lambda t, x: 0x21 << 25 | x << 7 | t
il = lambda t, i: ri16(0x81, t, i); ai = lambda t, a, i: ri10(0x1C, t, a, i); BI0 = rr(0x1A8, 0, 0); STOP = 0x3FFE
# r3: a number. The entry calls add5 (relative), then goes through a table of two addresses to twice or thrice; all of that needs the place at which the image is linked
def image(extra=()):
    W = [ila(2, 1 + k) for k in range(4)] + [0x40, 0, 0, 0x40, 0xC0DEC0DE, 4, AT, 4] + [0] * 4            # 16 words
    code = [ai(4, 3, 0), ri16(0x66, 0, 12), ri10(0x14, 5, 4, 1), rr(0x0C0, 5, 5, 5), rr(0x0C0, 5, 5, 5), ila(6, 0), rr(0x1C4, 6, 6, 5), rr(0x1DC, 6, 6, 5), rr(0x1A9, 0, 6), STOP, STOP, STOP]
    a = 16 + len(code); code[1] = ri16(0x66, 0, a - 17); body = [ai(3, 3, 5), *extra, BI0]; twice = a + len(body); body += [rr(0x0C0, 3, 3, 3), BI0]; thrice = a + len(body); body += [rr(0x0C0, 4, 3, 3), rr(0x0C0, 3, 4, 3), BI0]; n = a + len(body); n += -n % 4
    code[5] = ila(6, AT + 4 * n); w = W + code + body; w += [0x40200000] * (n - len(w)) + [AT + 4 * twice, AT + 4 * thrice, 0, 0]; w[5] = 4 * len(w); return struct.pack(f'>{len(w)}I', *w)
def translate(T, b):
    d = T / 'spu'; d.mkdir(exist_ok=True); (d / '00_module.bin').write_bytes(b); json.dump(dict(programs=[dict(kind='module', file=0, va=0x100000, size=len(b), entry=AT + 0x40, image='00_module.bin', loads=[dict(at=AT, file=0, bytes=len(b), memory=len(b), code=True)])]), open(d / 'index.json', 'w'))
    r = subprocess.run([sys.executable, '-B', str(K / 'tools/spu/translate.py'), str(d), str(T / 'g')], capture_output=True, text=True); return r.returncode, r.stdout + r.stderr
HARNESS = r"""#include <tmx/spu.h>
#include <cstdio>
#include <cstdlib>
using namespace tmx; namespace tmx { u32 spu_read_channel(Spu&, u8*, u32) { exit(4); } u32 spu_channel_count(Spu&, u8*, u32) { exit(4); } void spu_write_channel(Spu&, u8*, u32, u32) { exit(4); } u32 spu_stop(Spu&, u8*, u32 s, u32) { if (s != 0x3FFE) exit(5); return kSpuExit; } void spu_bad(Spu&, u32, const char* w) { puts(w); exit(6); }
bool spu_event_due(Spu&, bool) { return false; } }
#ifdef TMX_SPU_MFC
namespace tmx { void spu_command(Spu&, u8*, u32) { exit(4); } }
#endif
int main() { alignas(64) static u8 ls[0x40000]; static Spu c; const SpuProgram& p = *kSpuList[0]; FILE* f = fopen("spu/00_module.bin", "rb"); fread(ls + 0x4000, 1, 0x4000, f); spu::enter_spu_float_mode(); int bad = 0;
    for (u32 n = 0; n < 50; n++) { c = {}; c.ls = ls; spu_load(c, &p, 0); c.r[3] = _mm_set_epi32(n, 0, 0, 0); spu_run(c, ls, p.entry, kSpuExit); u32 want = (n + 5) * (n & 1 ? 3 : 2), got = spu::w0(c, 3); if (got != want || c.interpreted) { if (!bad++) printf("%u: %u, not %u; %llu interpreted\n", n, got, want, c.interpreted); } }
    printf("program of kind %u, %X to %X, entry %X, 50 runs, %d wrong\n", p.kind, p.lo, p.hi, p.entry, bad); return bad; }
"""
if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as T:
        T = Path(T); rc, s = translate(T, image()); say(rc == 0 and 'not translated' not in s, 'a module is translated, nothing is left over' + ('' if rc == 0 else s[-400:]))
        (T / 'h.cpp').write_text(HARNESS); r = subprocess.run([str(where.CLANG_CL), '-nologo', '-std:c++20', '-O1', '-EHsc', '-arch:AVX2', '-clang:-ffp-contract=off', '-clang:-frounding-math', '-w', '-D_CRT_SECURE_NO_WARNINGS', '-DTMX_SPU_ONLY_NARROW', f'-I{K / "runtime/include"}', 'h.cpp', str(K / 'runtime/src/spu_run.cpp'), *(f'g/{p.name}' for p in (T / 'g').glob('*.cpp')), '-Feh.exe'], cwd=T, capture_output=True, text=True)
        if r.returncode: say(False, 'it does not compile: ' + (r.stdout + r.stderr)[-900:])
        else: r = subprocess.run([str(T / 'h.exe')], cwd=T, capture_output=True, text=True); say(r.returncode == 0 and '50 runs, 0 wrong' in r.stdout and 'program of kind 0' in r.stdout, '   it runs at its place: ' + r.stdout.strip()[-200:])
        rc, s = translate(T, image([rr(0x1AB, 0, 3)])); say(rc == 0 and 'not translated: 1 instructions' in s and 'bisled' in s, 'an instruction that is refused is counted and named' + ('' if 'bisled' in s else '   ' + s[-300:]))
        rc, s = translate(T, image([ri16(0x62, 0, 0x100)])); say(rc == 0 and '1 jumps out of the image' in s and '-> 400' in s, 'a call out of the image is counted, with its place' + ('' if '-> 400' in s else '   ' + s[-300:]))
    with tempfile.TemporaryDirectory() as T:                              # pieces: modules linked for the very beginning can be loaded anywhere; one with much empty memory is a whole program and stays where it is
        for at, bss, want, said in ((0x60, 0x20, 'true', {}), (-0x20, 0, 'true', {}), (0x60, 0x16000, 'false', {}), (0x200, 0, 'false', {}), (0x80, 0x20, 'false', dict(anywhere=False)), (0x200, 0, 'true', dict(anywhere=True))):
            T = Path(T); b = struct.pack('>12I', *(ila(2, 1 + k) for k in range(4)), at + 0x30, 0, bss, at + 0x30, 0, 0, 0xDEADDEAD, 0xDEADDEAD) + struct.pack('>4I', ai(3, 3, 1), BI0, STOP, STOP); d = T / 'spu'; d.mkdir(exist_ok=True); (d / '00_module.bin').write_bytes(b)
            json.dump(dict(programs=[dict(kind='module', file=0, va=0x100000, size=len(b), entry=at + 0x30, image='00_module.bin', loads=[dict(at=at, file=0, bytes=len(b), memory=len(b), code=True)], **said)]), open(d / 'index.json', 'w')); r = subprocess.run([sys.executable, '-B', str(K / 'tools/spu/translate.py'), str(d), str(T / 'g')], capture_output=True, text=True)
            t = ''.join(x.read_text() for x in (T / 'g').glob('*_table.cpp')); say(r.returncode == 0 and f'0x{at + 0x30:X}, {want}, 0x100000' in t, f'a module linked for {at:X} with {bss:X} bytes of empty memory{', and the index says it' if said else ''}: ' + ('can be loaded anywhere' if want == 'true' else 'stays where it is') + ('' if r.returncode == 0 else r.stderr[-200:]))
    # ELF files: segments by { place, words, is it code }, one behind the other in the file. The code of the first calls the second, whose place is not the one it would have side by side with the first
    def elf(T, *segments, **more):
        head = 52 + 32 * len(segments); at = head; ph = b''; body = b''; loads = []
        for place, words, code in segments: b = struct.pack(f'>{len(words)}I', *words); ph += struct.pack('>8I', 1, at, place, place, len(b), len(b), 5 if code else 6, 16); loads.append(dict(at=place, file=at, bytes=len(b), memory=len(b), code=code)); body += b; at += len(b)
        b = b'\x7fELF\1\2\1' + bytes(9) + struct.pack('>HHIIIIIHHHHHH', 2, 23, 1, segments[0][0], 52, 0, 0, 52, 32, len(segments), 40, 0, 0) + ph + body; d = T / 'spu'; d.mkdir(exist_ok=True); (d / '00_elf.elf').write_bytes(b)
        json.dump(dict(programs=[dict(kind='elf', file=0, va=0x100000, size=len(b), entry=segments[0][0], name='', image='00_elf.elf', loads=loads, **more)]), open(d / 'index.json', 'w')); r = subprocess.run([sys.executable, '-B', str(K / 'tools/spu/translate.py'), str(d), str(T / 'g')], capture_output=True, text=True); t = ''.join(x.read_text() for x in (T / 'g').glob('*_table.cpp')); return t if r.returncode == 0 else r.stdout + r.stderr, [f'{{0x{l["at"]:X}, 0x{l["file"]:X}, 0x{l["bytes"]:X}}}' for l in loads]
    with tempfile.TemporaryDirectory() as T:
        T = Path(T); call = lambda a, b: ri16(0x66, 0, (b - a) // 4); first = [call(0x4000, 0x5000), BI0, STOP, STOP]; second = [ai(3, 3, 5), BI0, STOP, STOP]
        t, at = elf(T, (0x4000, first, True), (0x4800, [1, 2, 3, 4], False), (0x5000, second, True)); say(f'parts[] = {{ {at[0]}, {at[2]} }};' in t and ', 0, nullptr, 2, parts };' in t, 'an ELF file with code in two segments: its table names both, not the data between them')
        r = subprocess.run([str(where.CLANG_CL), '-nologo', '-std:c++20', '-O1', '-EHsc', '-arch:AVX2', '-clang:-frounding-math', '-w', '-D_CRT_SECURE_NO_WARNINGS', f'-I{K / "runtime/include"}', '-c', 'p00_table.cpp', '-Fotable.obj'], cwd=T / 'g', capture_output=True, text=True); say(r.returncode == 0, '   and that table compiles' + ('' if r.returncode == 0 else ': ' + (r.stdout + r.stderr)[-600:]))
        t, _ = elf(T, (0x4000, first, True), (0x4010, second, True)); say('parts' not in t and 'k_p00' in t, '   side by side: nothing to say')
        t, _ = elf(T, (0x4000, first, True), (0x5000, second, True), anywhere=True, entries=[]); say('parts' not in t and 'k_p00' in t, '   one that can be loaded anywhere has none')
        t, at = elf(T, (0x4000, first, True), (0x5000, [ai(3, 3, 9), BI0, STOP, STOP], True), (0x5000, second, True)); say(f'parts[] = {{ {at[0]}, {at[2]} }};' in t, '   of two overlays only the one that is translated')
    print('all right' if not bad else f'{bad} bad'); sys.exit(bad != 0)
