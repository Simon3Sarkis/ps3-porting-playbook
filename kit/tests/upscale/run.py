"""python run.py [--mutate] [--fetch FILES]: the tests of the upscalers that need no graphics card. sizes: sizes, shake and texture bias against AMD's own functions. --mutate: plants mistakes; each has to be noticed. --fetch FILES: the download (fetch.py). --connector FILES: makes and loads the connector for DLSS. --movie EXE: builds the player of recorded scenes for scenes.py"""
import os, subprocess, sys, shutil
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
H = Path(__file__).resolve().parent; T = H.parents[1]; S = T / 'runtime/src'; O = Path(os.environ.get('TMX_OUT', T / 'build/tests/upscale')); O.mkdir(parents=True, exist_ok=True); J = int(os.environ.get('TMX_JOBS', '2'))
CL = r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin\clang-cl.exe'; LOW = os.environ.get('PORT_LOW', ''); low = [sys.executable, LOW] if Path(LOW).exists() else []
F = ['-nologo', '-std:c++20', '-O1', '-EHsc', '-arch:AVX2', '-D_CRT_SECURE_NO_WARNINGS', '-w', f'-I{S}', f'-I{T}/third_party', f'-I{T}/third_party/fsr3/made']; LIB = ['advapi32.lib', 'user32.lib', 'shell32.lib']; FILES = ['upscale', 'upscale_files', 'upscale_fetch', 'upscale_amd', 'upscale_dlss', 'upscale_build', 'upscale_xess', 'upscale_fsr3', 'vk']
def cc(src, obj, *more): r = subprocess.run([*low, CL, *F, *more, '-c', str(src), f'-Fo{obj}'], capture_output=True, text=True, errors='replace'); return '' if not r.returncode else r.stdout + r.stderr
def link(exe, objs): r = subprocess.run([*low, CL, '-nologo', *map(str, objs), f'-Fe{exe}', '-link', *LIB], capture_output=True, text=True, errors='replace'); return '' if not r.returncode else r.stdout + r.stderr
def run(exe): r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60); return r.returncode, r.stdout
with ThreadPoolExecutor(J) as x: bad = [e for e in x.map(lambda n: cc(S / f'{n}.cpp' if n != 'sizes_test' else H / 'sizes_test.cpp', O / f'{n}.obj'), FILES + ['sizes_test']) if e]
if bad or (bad := link(O / 'sizes.exe', [O / f'{n}.obj' for n in FILES + ['sizes_test']])): sys.exit(str(bad)[:3000])
code, text = run(O / 'sizes.exe'); print('sizes:', text.strip()); wrong = code != 0
MF = [f'-I{T}/launcher', f'-I{T}/launcher/shared', f'-I{T}/launcher/src', f'-I{T}/runtime/include', '-DNOMINMAX', '-DUNICODE', '-D_UNICODE']
if e := cc(H / 'pages_test.cpp', O / 'pages_test.obj', *MF) or cc(S / 'upscale_menu.cpp', O / 'upscale_menu.obj', *MF) or cc(S / 'menu_texts.cpp', O / 'menu_texts.obj', *MF) or link(O / 'pages.exe', [O / f'{n}.obj' for n in ('pages_test', 'upscale_menu', 'menu_texts')]): sys.exit(e[:3000])
code, text = run(O / 'pages.exe'); print(text.strip()); wrong |= code != 0
if e := cc(H / 'variants_test.cpp', O / 'variants_test.obj') or link(O / 'variants.exe', [O / 'variants_test.obj', O / 'vk.obj']): sys.exit(e[:3000])
code, text = run(O / 'variants.exe'); print(text.strip()); wrong |= code != 0
if e := cc(H / 'change_test.cpp', O / 'change_test.obj') or link(O / 'change.exe', [O / 'change_test.obj', O / 'upscale.obj', O / 'vk.obj']): sys.exit(e[:3000])
code, text = run(O / 'change.exe'); print(text.strip()); wrong |= code != 0
if e := cc(H / 'product_test.cpp', O / 'product_test.obj') or cc(S / 'moves.cpp', O / 'moves.obj') or link(O / 'product.exe', [O / f'{n}.obj' for n in ('product_test', 'moves', 'upscale', 'vk')]): sys.exit(e[:3000])
code, text = run(O / 'product.exe'); print('moves, one matrix:', text.strip()); wrong |= code != 0
# what moved in a game with one matrix (product_test.cpp): mistakes for --mutate
PLANTED = [('if (world && !body && least == 0)', 'if (!body && least == 0)'), ('if (!world) found.push_back({ d.again, 0, 0, 0, ~0u, d.part });', ''), ('if (body) among(q.loose, d.loose);', ''), ('taken[best] = true; next = best + 1; const Drawn& o', 'next = best + 1; const Drawn& o'), ('o.part != d.part ||', ''), ('if (agree > most)', 'if (!most)'),
    ('sum += _mm_cvtss_f32(_mm_dp_ps(e, e, 0xF1)) + 1e-20f; } if (sum < least)', 'sum += 1; } if (sum < least)'), ('found.push_back({ d.again, o.slots, o.slots, o.count, o.again, d.part });', 'found.push_back({ d.again, o.slots, o.slots, o.count, d.again, d.part });'), ('pictures[now_ ^ (u32)before].streams[i]', 'pictures[now_].streams[i]'), ('if (k - m >= 4 && k - own >= 4) put(k);', '')]
U = 'upscale.cpp'; LATE = [(U, 'forget = true;', ''), (U, '|| s.find("RayRec") != s.npos) return 0;', ') return 0;'), (U, '|| s.find(quality) == s.npos', ''), (U, 's.find("Using DRS") != s.npos ||', ''), (U, 's.rfind("Preset")', 's.find("Preset")'), (U, 'preset_wanted = 0; } return false;', '} return false;'), (U, 'return m == DLSS ? preset_wanted.load() : 0;', 'return preset_wanted.load();'), (U, 'for (u32 i = 0; i < std::size(kPresets); i++) if (v', 'for (u32 i = 1; i < std::size(kPresets); i++) if (v'), (U, 'broken[n.maker] = "broken"; return false;', 'return false;'), (U, 'if (!fits(n, w.colour.w', 'if (false && !fits(n, w.colour.w'), (U, 'return near_(rw, w) && near_(rh, h)', 'return near_(rw, w) && near_(rh, h) && false'), (U, 'if (!c.it) { c = {}; return fail(); }', 'if (!c.it) c = {};'), (U, 'if (refused) w = "refused"; else', 'if (false) ; else'), (U, 'if (refused) return false; bool any', 'bool any')]; MUTANTS = [(U, '{ "balanced", "Balanced", 1.7 }, { "performance", "Performance", 2 }', '{ "balanced", "Balanced", 1.72 }, { "performance", "Performance", 2 }'), (U, '1 / 0.58', '1 / 0.6'), (U, '"Performance", 2.3', '"Performance", 2.0'), (U, 'm == DLSS ? 0.5', 'm == DLSS ? 1e-6'), (U, 'm == XESS ? 1 - 1e-6', 'm == XESS ? 0.5'), (U, ': 1e-6; }', ': 0.5; }'), (U, 'halton(shaken, 3) - 0.5f', 'halton(shaken, 2) - 0.5f'), (U, '8 * k * k', '4 * k * k'), (U, 'halton(shaken, 2) - 0.5f', 'halton(shaken, 2)'), (U, 'shaken % n + 1', '(shaken + 1) % n'),
    (U, '-std::log2(ratio)', 'std::log2(ratio)'), (U, '== XESS ? 0 : 1', '== XESS ? 1 : 0'), (U, 'if (!effects) return "effects";', ''), (U, 'pass ? "quality" :', 'pass ? "native" :'), (U, 'if (!on || !rw) { shake = { 0, 0 }; return; }', 'if (!on || !rw) return;'), ('picture_size.h', 'if (a.ratio > 0) a.scale = 1;', ''), ('picture_size.h', 's.w / a.ratio + a.rounding', 's.w / a.ratio'), ('picture_size.h', 's.h / a.ratio + a.rounding', 's.h / a.scale')]
MUTANTS += LATE
def mutant(k):
    f, old, new = MUTANTS[k]; d = O / f'm{k}'; shutil.rmtree(d, ignore_errors=True); d.mkdir(); s = (S / f).read_text('utf8')
    if s.count(old) != 1: return k, f'NOT PLANTED ({s.count(old)} places)'
    t = s.replace(old, new); (d / f).write_text(t, 'utf8'); base = {n: O / f'{n}.obj' for n in FILES + ['sizes_test']}
    if f.endswith('.h'): src = (H / 'sizes_test.cpp').read_text('utf8').replace(f'../../runtime/src/{f}', f); (d / 'sizes_test.cpp').write_text(src.replace('../../runtime/src/', ''), 'utf8'); what, file = 'sizes_test', d / 'sizes_test.cpp'
    else: what, file = f[:-4], d / f
    e = cc(file, d / f'{what}.obj', f'-I{d}')
    if e: return k, 'does not compile: ' + e[:200]
    base[what] = d / f'{what}.obj'; e = link(d / 'm.exe', base.values() if k < len(MUTANTS) - len(LATE) else [d / 'upscale.obj', O / 'change_test.obj', O / 'vk.obj'])
    if e: return k, 'does not link'
    c, _ = run(d / 'm.exe'); shutil.rmtree(d, ignore_errors=True); return k, 'noticed' if c else 'MISSED'
if '--mutate' in sys.argv:                                           # a variant that is not built in, for each of the three answers: in a copy of AMD's made files
    for file, old in (('ffx_fsr3upscaler_accumulate_pass_permutations.h', 0), ('ffx_fsr3upscaler_accumulate_pass_16bit_permutations.h', 0), ('ffx_fsr3upscaler_prepare_inputs_pass_permutations.h', 0)):
        d = O / 'mv'; shutil.rmtree(d, ignore_errors=True); shutil.copytree(T / 'third_party/fsr3', d / 'fsr3'); f = d / 'fsr3/made' / file; t = f.read_text('utf8'); i = t.index('_IndirectionTable[] = {') + 23; j = t.index('}', i); v = [int(x) for x in t[i:j].split(',')]; most = max(v); v = [most if x == old else x for x in v]; f.write_text(t[:i] + ' ' + ', '.join(map(str, v)) + ' ' + t[j:], 'utf8')
        r = subprocess.run([*low, CL, *[x for x in F if 'third_party' not in x], f'-I{d}', f'-I{d}/fsr3/made', f'-I{T}/third_party', '-c', str(H / 'variants_test.cpp'), f'-Fo{d}/v.obj'], capture_output=True, text=True, errors='replace'); e = r.returncode and r.stdout + r.stderr or link(d / 'v.exe', [d / 'v.obj', O / 'vk.obj']); c, x = run(d / 'v.exe') if not e else (0, e); print('a variant less in', file, 'noticed' if c and 'MISSING' in x else 'MISSED ' + x[:300]); wrong |= not (c and 'MISSING' in x); shutil.rmtree(d, ignore_errors=True)
if '--mutate' in sys.argv:
    with ThreadPoolExecutor(J) as x: r = list(x.map(mutant, range(len(MUTANTS))))
    for k, t in r: t == 'noticed' or print(k, t, MUTANTS[k][1][:70])
    n = sum(t == 'noticed' for _, t in r); print(f'mistakes: {n} of {len(r)} noticed'); wrong |= n != len(r)
if '--fetch' in sys.argv:
    e = [cc(H / 'fetch_test.cpp', O / 'fetch_test.obj', '-DTMX_FETCH_TEST'), cc(S / 'upscale_fetch.cpp', O / 'fetch_t.obj', '-DTMX_FETCH_TEST'), cc(S / 'upscale_files.cpp', O / 'files_t.obj', '-DTMX_FETCH_TEST')]
    if any(e) or (e := link(O / 'fetch.exe', [O / 'fetch_test.obj', O / 'fetch_t.obj', O / 'files_t.obj'])): sys.exit(str(e)[:3000])
    wrong |= subprocess.run([sys.executable, H / 'fetch.py', O / 'fetch.exe', sys.argv[sys.argv.index('--fetch') + 1]]).returncode != 0
if '--connector' in sys.argv:                                        # FOLDER: dlss-310.9.16 with NVIDIA's files, fetched by the developer. Never delivered
    if e := cc(H / 'connector_test.cpp', O / 'connector_test.obj') or link(O / 'connector.exe', [O / 'connector_test.obj'] + [O / f'{n}.obj' for n in ('upscale', 'upscale_files', 'upscale_fetch', 'upscale_build', 'upscale_dlss', 'vk')]): sys.exit(e[:3000])
    src = Path(sys.argv[sys.argv.index('--connector') + 1]) / 'dlss-310.9.16'; up = O / 'a folder with spaces' / 'upscalers'; f = up / 'dlss-310.9.16'; shutil.rmtree(up, ignore_errors=True); f.mkdir(parents=True); [shutil.copyfile(p, f / p.name) for p in src.iterdir() if p.is_file() and not p.name.startswith('dlss_connect')]; tools = os.environ.get('TMX_LLVM', str(Path(CL).parents[1])); mine = {p.name for p in f.iterdir()}; old = f / 'dlss_connect-1.dll'; old.write_bytes(b'of an older version'); oldsum = up / 'dlss_connect-1.dll.sha256'; oldsum.write_text('0' * 64)
    def ask(*a, **k): return subprocess.run([str(O / 'connector.exe'), *a], capture_output=True, text=True, timeout=90, env=dict(os.environ, TMX_UPSCALERS=str(up), TMX_LLVM=tools) | k).stdout
    def need(ok, what, t=''): global wrong; wrong |= not ok; print('right' if ok else 'WRONG', what, '' if ok else t[:800])
    t = ask(); need('is made' in t and 'connector right, another version refused yes, Visual C++ libraries needed 0' in t, 'made and loaded', t); need(not old.exists() and not oldsum.exists(), 'the connector of an older version is gone'); need({p.name for p in f.iterdir()} == mine | {'dlss_connect-2.dll'}, 'nothing else is left in the folder', str(list(f.iterdir()))); t = ask(); need('is made' not in t and 'connector right' in t, 'not made twice', t)
    c = f / 'dlss_connect-2.dll'; b = bytearray(c.read_bytes()); b[len(b) // 2] ^= 1; c.write_bytes(b); t = ask(); need('is not the one that this PC made' in t and 'is made' in t and 'connector right' in t and c.read_bytes() != bytes(b), 'a changed connector is not loaded but made again', t); r = up / 'dlss_connect-2.dll.sha256'; r.write_text('0' * 64); t = ask(); need('is made' in t and 'connector right' in t and r.read_text() != '0' * 64, 'so it is when its checksum does not fit', t); r.unlink(); c.write_bytes(b); t = ask(TMX_LLVM=str(up)); need('files no' in t, 'and without a compiler it is not used at all', t); t = ask(); need('connector right' in t, 'and with one it is there again', t)
    (f / 'mine.txt').write_text('stays'); t = ask('away'); need('goes later 1, nothing missing yet 1, kept after all 1, goes later again 1' in t, 'REMOVE while it is in use, KEEP IT, REMOVE', t); t = ask(); need('files no' in t and [p.name for p in f.iterdir()] == ['mine.txt'] and not r.exists(), 'gone at the next start, a file that is not ours stays', t + str(list(f.iterdir()))); (f / 'mine.txt').unlink(); [shutil.copyfile(p, f / p.name) for p in src.iterdir() if p.is_file() and not p.name.startswith('dlss_connect')]
    t = ask(TMX_LLVM=str(up)); need('files no' in t and 'cannot be' in t, 'no compiler: said, and DLSS counts as not there', t); need({p.name for p in f.iterdir()} == mine, 'and nothing half is left', str(list(f.iterdir()))); h = f / 'nvsdk_ngx_vk.h'; b = h.read_bytes(); h.write_bytes(b.replace(b'#ifndef', b'#ifdef ', 1)); t = ask(); need('files no' in t and 'is not the file of' in t and 'is made' not in t, "a changed header of NVIDIA's is not used", t); h.write_bytes(b); shutil.rmtree(up, ignore_errors=True)
if '--mutate' in sys.argv:
    def planted(k):
        old, new = PLANTED[k]; d = O / f'p{k}'; shutil.rmtree(d, ignore_errors=True); d.mkdir(); t = (S / 'moves.cpp').read_text('utf8')
        if t.count(old) != 1: return f'{k} NOT PLANTED ({t.count(old)} places)'
        (d / 'moves.cpp').write_text(t.replace(old, new), 'utf8'); e = cc(d / 'moves.cpp', d / 'moves.obj') or link(d / 'p.exe', [O / 'product_test.obj', d / 'moves.obj', O / 'upscale.obj', O / 'vk.obj'])
        if e: return f'{k} does not compile: {e[:200]}'
        c, _ = run(d / 'p.exe'); shutil.rmtree(d, ignore_errors=True); return '' if c else f'{k} MISSED: {old[:80]}'
    with ThreadPoolExecutor(J) as x: r = [t for t in x.map(planted, range(len(PLANTED))) if t]
    print(f'moves, one matrix: {len(PLANTED) - len(r)} of {len(PLANTED)} planted mistakes noticed', *r, sep='\n  '); wrong |= bool(r)
if '--movie' in sys.argv:
    M = 'rsx mirror pipes programs surfaces direct shelf shaders decode state passes passes_a passes_b passes_up post_game'.split(); G = [f'-I{T}/runtime/include', f'-I{T}/tests/gpu', '-clang:-ffp-contract=off', '-clang:-frounding-math']
    with ThreadPoolExecutor(J) as x: e = [e for e in x.map(lambda n: cc(H / 'movie.cpp' if n == 'movie' else S / f'{n}.cpp', O / f'm_{n}.obj', *G), M + ['movie']) if e]
    if e or (e := link(sys.argv[sys.argv.index('--movie') + 1], [O / f'm_{n}.obj' for n in M + ['movie']] + [O / f'{n}.obj' for n in FILES])): sys.exit(str(e)[:3000])
    print('the player is built')
sys.exit(wrong)
