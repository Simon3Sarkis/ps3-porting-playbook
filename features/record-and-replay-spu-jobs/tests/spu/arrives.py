"""python tests/spu/arrives.py [CASES] [--mutate]     which translated program counts as loaded while code arrives in local store: code_arrives, cut out of runtime/src/spu_threads.cpp, on made-up transfers (arrives.cpp). --mutate plants mistakes, each must be noticed"""
import os, re, subprocess, sys
from pathlib import Path
R = Path(os.environ.get('TMX_ROOT', Path(__file__).resolve().parents[2])); H = Path(__file__).resolve().parent; O = R / 'build/tests/arrives'; O.mkdir(parents=True, exist_ok=True)
CL = r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin\clang-cl.exe'
def lines(t, *starts):
    L = t.split('\n'); r = []
    for s in starts:
        i = [k for k, l in enumerate(L) if l.startswith(s)]
        if len(i) != 1: sys.exit(f'{len(i)} times in the source: {s}')
        i = j = i[0]
        if L[i].count('{') > L[i].count('}'):
            while L[j] != '}': j += 1
        r += L[i:j + 1]
    return '\n'.join(r) + '\n'
def cut(change=None):
    t, s = ((R / 'runtime/src' / f).read_bytes().decode('utf8').replace('\r\n', '\n') for f in ('spu_threads.cpp', 'spu_run.cpp'))
    if change:
        assert t.count(change[0]) + s.count(change[0]) == 1, change[0]; t, s = t.replace(*change), s.replace(*change)
    gate = re.findall(r'#else\s+if \((.*?)\) code_arrives\(t, lsa, ea, n\);\s+#endif', t); assert len(gate) == 1, gate       # the other branch, TMX_LOOK_ALWAYS, is for tests/system/spu.cpp
    first = [l for l in t.split('\n') if l.startswith(('    if (image_low == ~0u', '    if (image_page.empty()'))]; assert len(first) == 3, first
    return 'void spu_overwritten(Spu& c, u32 k, u32 from, u32 to);\n' + lines(s, 'void spu_overwritten(Spu& c, u32 k', 'void spu_load(Spu& c, const') + lines(t, 'static u32 image_low', 'static bool maps_code(', 'static bool maps_image(', 'static void map_code(', 'static bool touches_code(', 'static struct { u32 begin, size; } images', 'static u32 image_of(', 'static u64 loaded_sum(', 'static void code_arrives(') + 'static void begin() {\n' + '\n'.join(first) + '\n}\n#define GATE (' + gate[0] + ')\n'
def run(change, n):
    (O / 'arrives.inl').write_text(cut(change), 'utf8'); x = O / 'arrives.exe'
    r = subprocess.run([CL, '-nologo', '-std:c++20', '-O2', '-w', '-EHsc', '-arch:AVX2', f'-I{O}', str(H / 'arrives.cpp'), f'-Fo{O / "arrives.obj"}', f'-Fe{x}'], capture_output=True, text=True)
    if r.returncode: sys.exit(r.stdout[-2000:] + r.stderr[-500:])
    r = subprocess.run([str(x), str(n)], capture_output=True, text=True, timeout=300); return r.returncode, r.stdout
MUTANTS = [
    ('bias : 0, at, at + size);', 'bias : 0, 0, 0x40000);'),                                                         # the whole program counts from its first piece on
    ('if (maps_code(t, lsa, n) || maps_image(ea, n)) code_arrives', 'if (n >= 64 && (maps_code(t, lsa, n) || maps_image(ea, n))) code_arrives'),              # small transfers are not looked at
    ('if (maps_code(t, lsa, n) || maps_image(ea, n)) code_arrives', 'if (maps_image(ea, n)) code_arrives'),                                  # data over code is not looked at
    ('if (!equal) { u32 n = c.loaded_count;', 'if (false) { u32 n = c.loaded_count;'),
    ('if (loaded_sum(t.c) != was) map_code(t);', ''),                                                        # the map is never made
    ('h = (h ^ l.lo ^ (u64)l.hi << 32) * 0x9E3779B97F4A7C15 ^ h >> 29;', ''),                                # nor made again when only the borders of a program change
    ('h = (h ^ l.lo ^ (u64)l.hi << 32)', 'h = (h ^ l.lo)'),                                                  # nor when only its end does
    ('h = (h ^ l.lo ^ (u64)l.hi << 32)', 'h = (h ^ (u64)l.hi << 32)'),                                       # nor when only its beginning does
    ('l.bias, l.hi); if (a >= b', 'l.bias, l.hi - 0x400); if (a >= b'),                                      # its last KB is missing
    ('x <= (images[i].begin + images[i].size - 1 - image_low) >> 12', 'x < (images[i].begin + images[i].size - 1 - image_low) >> 12'),       # the last page of an image is missing
    ('at >= l.lo && at + size <= l.hi) there', 'at < l.hi && at + size > l.lo) there'),                      # a piece that sticks out of what is there counts as there
    ('if (l.program == &q && l.bias == bias) { if (at', 'if (l.program == &q) { if (at'),                   # at another place too
    ('if (joins || touches_code(', 'if (!joins && touches_code('),                                             # nothing is put together
    ('else if (l.lo <= hi && l.hi >= lo) {', 'else {'),                                                    # parts with a hole between them count as one
    ('lo = lo < l.lo ? lo : l.lo; hi', 'hi'),                                                               # what came before is forgotten
]
n = int(next((a for a in sys.argv[1:] if a.isdigit()), 1000000)); code, out = run(None, n); print(out.strip()); ok = not code
if '--mutate' in sys.argv:
    for m in MUTANTS: code, out = run(m, n); print('noticed    ' if code else 'NOT NOTICED', m[0].strip()[:90], '|', out.strip().split('\n')[-1][-150:]); ok &= bool(code)
    run(None, 1000)
print('arrives:', 'good' if ok else 'BAD'); sys.exit(not ok)
