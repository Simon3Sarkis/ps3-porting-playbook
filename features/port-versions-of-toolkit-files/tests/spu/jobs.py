"""Runs recorded SPU jobs of the game again and compares everything they do with the recording:  python tests/spu/jobs.py [FILES] [settings of jobs.cpp]
    --lib FILE        the translated programs, default build/spu_every/spu.lib (TMX_OUT=build/spu_every TMX_FLAGS=-DTMX_SPU_EVERY_CHANNEL python tools/build_spu.py: every channel goes through the test)        --include DIR   where tmx/spu.h is, default runtime/include        --out DIR   default build/tests/spu/jobs
    --loops           with the native loop of program 01 (runtime/src/effects_cull.cpp), and only that program unless --only says otherwise
    --mutate          does the comparison notice mistakes? The programs are compiled again with a mistake in spu.h or in the generated code
FILES: default build/capture/jobs/some*.jobs. some*: single jobs of every program; picture*: every job of whole pictures. --time 20 measures, --only 14,24 takes some programs, --interpret interprets."""
import concurrent.futures as cf, os, shutil, subprocess, sys
from pathlib import Path
R = Path(__file__).resolve().parents[2]; os.chdir(R); CL = r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin\clang-cl.exe'
FLAGS = '-nologo -std:c++20 -O2 -EHsc -arch:AVX2 -clang:-ffp-contract=off -clang:-frounding-math -D_CRT_SECURE_NO_WARNINGS -DTMX_SPU_EVERY_CHANNEL -DNOMINMAX -Wno-unused-label'.split()
def take(args, name, default):
    if name not in args: return default
    i = args.index(name); v = args[i + 1]; del args[i:i + 2]; return v
def loops(out, change=lambda s: s):  # sources of the native loop; the programs that are native as a whole stay translated (TMX_NATIVE)
    out.mkdir(parents=True, exist_ok=True); (out / 'g.cpp').write_text('namespace tmx::rt { unsigned char* g; }\n'); (out / 'effects_cull.cpp').write_text(change(Path('runtime/src/effects_cull.cpp').read_text(encoding='utf-8')), encoding='utf-8', newline='\n')
    return [out / 'g.cpp', out / 'effects_cull.cpp', Path('runtime/src/effects_native.cpp')]
LOOP_ENV = {'TMX_NATIVE': ','.join(str(n) for n in range(2, 60))}
def build(out, include, lib, extra=()):  # extra: sources whose functions replace those of the library
    out.mkdir(parents=True, exist_ok=True); exe = out / 'jobs.exe'; src = [Path('tests/spu/jobs.cpp'), *extra]
    if not extra and exe.exists() and exe.stat().st_mtime > max(p.stat().st_mtime for p in [src[0], Path(lib), *Path(include).glob('tmx/*.h')]): return exe
    r = subprocess.run([CL, *FLAGS, f'-I{include}', '-Iruntime/src', '-Igenerated/spu', *map(str, src), str(lib), f'-Fe{exe}', f'-Fo{out}\\', '-link', '-stack:67108864'], capture_output=True, text=True)
    if r.returncode: sys.exit((r.stdout + r.stderr)[-3000:])
    return exe
# mistakes: (program whose code is compiled again, file, old, new). h: spu.h, otherwise a file of generated/spu
MISTAKES = [   # in what the quick versions of spu.h and the generated code use; the programs' own sources are compiled for AVX2 only here, so --mutate runs with TMX_SPU_NARROW=1
    (14, 'h', 'V fma(V a, V b, V k) { return vi(_mm_fmadd_ps(vf(a), vf(b), vf(k))); }', 'V fma(V a, V b, V k) { return vi(_mm_add_ps(_mm_mul_ps(vf(a), vf(b)), vf(k))); }'),
    (24, 'h', 'V rotqbyi(V a, s32 i) { return turn_bytes(a, (u32)i); }', 'V rotqbyi(V a, s32 i) { return turn_bytes(a, (u32)i & 7); }'),
    (33, 'h', 'V selb(V a, V b, V k) { return _mm_blendv_epi8(a, b, k); }', 'V selb(V a, V b, V k) { return _mm_xor_si128(_mm_blendv_epi8(a, b, k), _mm_and_si128(k, _mm_set_epi32(1, 0, 0, 0))); }'),
    (34, 'h', 'V fm(V a, V b) { return vi(_mm_mul_ps(vf(a), vf(b))); }', 'V fm(V a, V b) { V x = vi(_mm_mul_ps(vf(a), vf(b))); return _mm_xor_si128(x, _mm_set_epi32(0, 1, 0, 0)); }'),
    (23, 'h', 'V shufb(V a, V b, V k) { V n = _mm_xor_si128(k, i8(15)); return _mm_blendv_epi8(', 'V shufb(V a, V b, V k) { V n = _mm_xor_si128(k, _mm_set_epi32(0x0F0F0F0F, 0x0F0F0F0F, 0x0F0F0F0F, 0x0F0F0F0E)); return _mm_blendv_epi8('),
    (1, 'h', 'V fcgt(V a, V b) { return vi(_mm_cmpgt_ps(vf(a), vf(b))); }', 'V fcgt(V a, V b) { return vi(_mm_cmpge_ps(vf(a), vf(b))); }'),
    (13, 'h', 'void store(u8* ls, u32 at, V x) { _mm_store_si128((V*)(ls + (at & kLs)), rev(x)); }', 'void store(u8* ls, u32 at, V x) { _mm_store_si128((V*)(ls + (at & kLs)), rev(_mm_and_si128(x, _mm_set_epi32(-1, -1, -1, -2)))); }'),
    (32, 'h', 'V load(const u8* ls, u32 at) { return rev(_mm_load_si128((const V*)(ls + (at & kLs)))); }', 'V load(const u8* ls, u32 at) { return rev(_mm_load_si128((const V*)(ls + (at & kLs & ~16u)))); }'),
    (14, 'h', 'c.at = pc; spu_write_channel(c, ls, n, w0(t));', 'c.at = pc; spu_write_channel(c, ls, n, n == 19 ? w0(t) & ~127u : w0(t));'),
    (14, 'h', '', ''), (24, 'h', '', ''), (33, 'h', '', ''), (34, 'h', '', ''), (23, 'h', '', ''), (1, 'h', '', ''), (13, 'h', '', ''), (32, 'h', '', ''),
    (1, 'loop', 'keep = front & (good | ~whole)', 'keep = front & good'), (1, 'loop', 'add(left_, -(s32)(8 * done))', 'add(left_, -(s32)(8 * done + 8))'), (1, 'loop', '', ''),   # is the native loop really called, by both builds?
]
def one_mistake(n, files, out, lib):
    p, where, old, new = MISTAKES[n]; o = (out / f'm{n}').resolve()
    if where == 'loop':
        t = Path('runtime/src/effects_cull.cpp').read_text(encoding='utf-8')
        if old and t.count(old) != 1: return n, f'mistake {n}: "{old}" is not there once', False
        exe = build(o, 'runtime/include', lib, loops(o, lambda s: s.replace(old, new) if old else s)); rs = [subprocess.run([str(exe), *files, '--abi', '--only', str(p)], capture_output=True, text=True, env=dict(os.environ, **LOOP_ENV, **e)) for e in ({}, {'TMX_SPU_NARROW': '1'})]
        seen = [r.returncode in (1, 5) and ('DIFFERENT' in r.stdout or 'HANGS' in r.stdout) for r in rs]; return n, next((l for r in rs for l in r.stdout.splitlines() if l.startswith(('DIFFERENT', 'HANGS'))), ''), all(seen) if old else any(seen)
    (o / 'include/tmx').mkdir(parents=True, exist_ok=True); s = Path('runtime/include/tmx/spu.h').read_text(encoding='utf-8')
    if old == new: pass     # the control: compiled the same way without a mistake, must not be 'noticed'
    elif s.count(old) != 1: return n, f'mistake {n}: "{old}" is not there once', False
    (o / 'include/tmx/spu.h').write_text(s.replace(old, new), encoding='utf-8', newline='\n'); shutil.copy2('runtime/include/tmx/ppu.h', o / 'include/tmx/ppu.h')
    exe = build(o, o / 'include', lib, sorted(Path('generated/spu').glob(f'p{p:02}_*.cpp'))); r = subprocess.run([str(exe), *files, '--abi', '--only', str(p)], capture_output=True, text=True, env=dict(os.environ, TMX_SPU_NARROW='1'))
    return n, next((l for l in r.stdout.splitlines() if l.startswith(('DIFFERENT', 'HANGS'))), ''), r.returncode in (1, 5) and ('DIFFERENT' in r.stdout or 'HANGS' in r.stdout)
if __name__ == '__main__':
    a = sys.argv[1:]; lib = take(a, '--lib', 'build/spu_every/spu.lib'); include = take(a, '--include', 'runtime/include'); out = Path(take(a, '--out', 'build/tests/spu/jobs')); files = [x for x in a if x.endswith('.jobs')]; a = [x for x in a if not x.endswith('.jobs')]
    files = files or [str(p) for p in sorted(Path('build/capture/jobs').glob('some*.jobs'))]
    if not files: sys.exit('no recordings in build/capture/jobs')
    if '--mutate' in a:
        missed = 0
        with cf.ThreadPoolExecutor(3) as ex:
            for n, line, seen in ex.map(lambda n: one_mistake(n, files, out, lib), range(len(MISTAKES))):
                if MISTAKES[n][2] == MISTAKES[n][3]: missed += seen; print('control    ' if not seen else 'WRONG WITHOUT A MISTAKE', n, f'p{MISTAKES[n][0]:02}', line[:200]); continue
                missed += not seen; print('noticed    ' if seen else 'NOT NOTICED', n, f'p{MISTAKES[n][0]:02}', line[:200])
        print(f'{len(MISTAKES) - missed} of {len(MISTAKES)} as they should be'); sys.exit(missed > 0)
    if '--loops' in a:
        a.remove('--loops'); out = out / 'loops'; sys.exit(subprocess.call([str(build(out, include, lib, loops(out)).resolve()), *files, *a, *([] if '--only' in a else ['--only', '1'])], env=dict(os.environ, **LOOP_ENV)))
    sys.exit(subprocess.call([str(build(out, include, lib).resolve()), *files, *a]))
