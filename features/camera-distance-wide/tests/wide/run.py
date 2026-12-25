"""Pictures of other shapes, without the game (15 s with the building): python tests/wide/run.py [CASE ...]
    --mutate [FIRST LAST]   plants the mistakes below one at a time in a copy; the cases have to notice every one
Takes runtime/src/wide.cpp and settings.cpp, and generated/ppu: every function in tools/ppu/hooks.h has to ask the code table first. TMX_ROOT, TMX_TEST_OUT, TMX_GENERATED: another project, output, translated code."""
import os, re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
R = Path(os.environ.get('TMX_ROOT', Path(__file__).resolve().parents[2])); os.chdir(R); O = Path(os.environ.get('TMX_TEST_OUT', 'build/tests/wide')); O.mkdir(parents=True, exist_ok=True); GEN = Path(os.environ.get('TMX_GENERATED', 'generated/ppu')); SRC = Path('runtime/src')
CL = r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin\clang-cl.exe'
FLAGS = '-nologo -std:c++20 -O1 -EHsc -arch:AVX2 -clang:-ffp-contract=off -clang:-frounding-math -D_CRT_SECURE_NO_WARNINGS -Iruntime/include -Ithird_party -w'.split()
ASKS = re.compile(r'TM_FUNC\(f_([0-9A-F]{8})\) \{\n(\{ tmx::Fn\* h = .*\})\n')
def translated():                                                      # the functions that ask, and how one of them does it
    found = {}
    for p in GEN.glob('ppu_0*.cpp'): found |= {int(a, 16): l for a, l in ASKS.findall(p.read_text(encoding='utf8', errors='replace').replace('\r\n', '\n'))}
    want = {int(x, 16) for x in re.findall(r'0x([0-9A-F]{8})', Path('tools/ppu/hooks.h').read_text(encoding='utf8'))}; used = {int(x, 16) for x in re.findall(r'^(?:HOOK|FLAT|LEVEL)\(([0-9A-F]{8})|[ )](?:HOOK|FLAT|LEVEL)\(([0-9A-F]{8})', (SRC / 'wide.cpp').read_text(encoding='utf8'), re.M) for x in x if x}
    used.add(0x680C60)                                                 # camera.cpp
    bad = [f'{x:08X} is taken over in wide.cpp but not in hooks.h' for x in used - want] + [f'{x:08X} is in hooks.h but nobody takes it over' for x in want - used] + [f'{x:08X} does not ask: generated/ppu is older than tools/ppu/hooks.h, translate again' for x in want - found.keys()] + [f'{x:08X} asks, but is not in hooks.h' for x in found.keys() - want]
    bad += [f'{x:08X}: {l}' for x, l in found.items() if l != f'{{ tmx::Fn* h = tmx::g_code[(0x{x:X} - tmx::g_code_begin) / 4]; if (h != f_{x:08X} && !c.pad0) return h(c, m); c.pad0 = 0; }}']
    return found.get(0x6A6830), bad
def build(out, src=SRC, line=None):
    out.mkdir(parents=True, exist_ok=True); line = line or '{}'; (out / 'hooks_case.inc').write_text('static const tmx::u32 kCase = 0x6A6830; static void (*case_body)();\nstatic TM_FUNC(f_case) {\n' + line.replace('f_006A6830', 'f_case') + '\ncase_body(); }\n')
    r = subprocess.run([CL, *FLAGS, f'-I{out}', f'-I{src}', f'-I{SRC}', 'tests/wide/wide_test.cpp', str(src / 'settings.cpp' if (src / 'settings.cpp').exists() else SRC / 'settings.cpp'), f'-Fo{out}/', f'-Fe{out}/wide_test.exe', '-link', 'user32.lib'], capture_output=True, text=True, errors='replace'); return (r.stdout + r.stderr)[:3000] if r.returncode else ''
def go(out, names):
    def one(n):
        try: r = subprocess.run([str((out / 'wide_test.exe').resolve()), n], capture_output=True, text=True, errors='replace', timeout=60)
        except subprocess.TimeoutExpired: return n, 1, f'{n}: does not end'
        return n, r.returncode, r.stdout.strip() or f'{n}: ended with {r.returncode & 0xFFFFFFFF:X}'
    with ThreadPoolExecutor(6) as ex: return list(ex.map(one, names))
MUTANTS = [                                                            # file, what is there once, the mistake. "line": the line at the start of a translated function
    ('wide.cpp', 'fabsf(a / (16 / 9.f) - 1) < 0.01f ? 0.5625f : 1 / a', '1 / a'), ('wide.cpp', 'std::clamp(a, 1.3336f, 5.f)', 'std::clamp(a, 1.f, 5.f)'), ('wide.cpp', '&& asked.more == 1 && !list_', '&& false && !list_'), ('wide.cpp', '* (shape < 0.5625f ? 0.5625f / shape : 1.f) * more', '* more'), ('wide.cpp', '0.5625f / shape : 1.f) * more;', '0.5625f / shape : 1.f);'),
    ('wide.cpp', 'if (!c[824] || !screens(c)) return; ', 'if (!screens(c)) return; '), ('wide.cpp', 'if (!c[824] || !screens(c)) return; ', 'if (!c[824]) return; '), ('wide.cpp', '{ shape, lf(g + 0x1A41584) }', '{ shape, shape }'), ('wide.cpp', 'sf(c + 808, atanf(t) * 114.59156f); c[825] = 1;', 'sf(c + 808, atanf(t) * 114.59156f);'), ('wide.cpp', 'if (s != shape) for', 'if (false) for'), ('wide.cpp', 'seconds() - since > 0.25', 'true'), ('wide.cpp', 'guest(c, m, 0x6C02C0);', ''),
    ('wide.cpp', '!edges || in_menu() ? w / 2 :', ''), ('wide.cpp', 'b < w * 0.66f && a + b < w * 0.5f ? 0 :', 'b < w * 0.5f ? w / 2 :'), ('wide.cpp', 'sf(r, a); sf(r + 8, b);\n', '\n'), ('wide.cpp', 'fabsf(d) > 160', 'false'), ('wide.cpp', 'fabsf(d) > 160', 'true'), ('wide.cpp', 'spot.depth ? over((x0 + x1) / 2) : by_a_car', 'by_a_car'),
    ('wide.cpp', 'lr == 0x1DCBA4 || ', ''), ('wide.cpp', 'black(c, m); c.pad0 = 1; }', 'c.pad0 = 1; }'), ('wide.cpp', 'st32(m + 0x1A27750, colour);', ''), ('wide.cpp', '&& lr != 0x359828) return', ') return'), ('wide.cpp', 'x0 <= from + 1 && x1 >= from + w - 1', 'false'), ('wide.cpp', 'else if (KIND == WHOLE) x0 = from, x1 = from + w;', 'else if (KIND == WHOLE) return f(c, m);'),
    ('wide.cpp', 'x0 -= how == 1 ? n : how == 2 ? n / 2 : 0;', ''), ('wide.cpp', 'best = std::max(best, line); line = 0;', ''), ('wide.cpp', 'u8* r = m + kRect + 4 * up;', 'u8* r = m + kRect;'), ('wide.cpp', 'if (squeeze != 1 && (lr == 0xA9534', 'if (false && (lr == 0xA9534'), ('wide.cpp', 'floorf(p + (x - p) * squeeze)', 'floorf(x)'), ('wide.cpp', 'sf(g + 0x137AF4, 1 / more);', ''), ('wide.cpp', 'sf(g + 0xD6D30, 1 / more);', ''),
    ('wide.cpp', 'edges && at > 0.3f', 'false'), ('wide.cpp', '|| (solid_from >= 0xABAA8 && solid_from < 0xAE000)', ''), ('wide.cpp', 'if (hit == (1u << 25) - 1) return true;', ''), ('wide.cpp', 'if (hit == (1u << 25) - 1) return true;', 'if (hit) return true;'), ('wide.cpp', '|| video_shown) return false;', ') return false;'), ('wide.cpp', 'if (kind != 4 ||', 'if (true ||'), ('wide.cpp', 'if (wide) place_film(c, m, o, film.from[up], film.size[up]);', ''),
    ('wide.cpp', 'if ((u32)ld32(q + 8) + 32 > (u32)ld32(q + 4)) {', 'if (false) {'), ('wide.cpp', 'st32(v + 8, (w - n) / 2);', ''), ('settings.cpp', 's.kind == 4) {', 's.kind == 5) {'), ('settings.cpp', 'n == (int)v.size() && b > 0 &&', 'b > 0 &&'), ('settings.cpp', '4, 1.333, 5 }', '4, 0.1, 50 }'), ('wide.cpp', 'a.edges = v == "edges";', ''),
    ('wide.cpp', 'if (taken_over) return;', ''), ('wide.cpp', 'asked = a; take_over(); news = true;', 'asked = a; news = true;'), ('wide.cpp', 'asked = a; take_over(); news = true;', 'asked = a; take_over(); use(asked);'), ('wide.cpp', 'before_.push_back(shape); fixed_ = a.fixed;', '(void)0; fixed_ = a.fixed;'), ('wide.cpp', 'a.edges == asked.edges) return true;', 'false) return true;'), ('wide.cpp', 'return { from, w, up != 0 };', 'return { from, w, false };'), ('wide.cpp', 'if (up && many)', 'if (false)'), ('wide.cpp', 'if (!by_a_car((u32)c.lr)) return', 'if (true) return'), ('wide.cpp', 'if (!by_a_car((u32)c.lr)) return', 'if (false) return'), ('wide.cpp', ': by_a_car(lr) ? (x0 + x1) / 2 :', ':'), ('wide.cpp', 'lr < 0xB6900', 'lr < 0xB6B00'), ('wide.cpp', 'if (n < 2 || n > 4 ||', 'if (true ||'), ('wide.cpp', '|| in_menu()) return', ') return'), ('wide.cpp', '!edges || in_menu() ?', '!edges ?'), ('wide.cpp', 'lo[1] < e - 6 && hi[1] > e + 6', 'false'), ('wide.cpp', 'lo[1] < e - 6 && hi[1] > e + 6', 'lo[1] < e && hi[1] > e'), ('wide.cpp', 'middle ? wide / 2 : pivot(', 'pivot('), ('wide.cpp', 'edge *= v / shape * a / 0.91633f;', ''), ('wide.cpp', 'edge *= v / shape * a / 0.91633f;', 'edge *= v / shape;'), ('wide.cpp', '? r - 12 : r;', '? r : r;'), ('wide.cpp', 'if (up) { best = { v[1], v[3], true }; continue; }', 'if (up) continue;'),
    ('wide.cpp', 'c.pad0 = 1; if (squeeze == 1) return f(c, m); u8* r', 'c.pad0 = 1; u8* r'), ('wide.cpp', 'c.f[1] = shape, tell_screen();', 'c.f[1] = shape + 1e-6, tell_screen();'),
    ('line', 'if (h !=', 'if (false && h !='), ('line', ' && !c.pad0', ''), ('line', 'c.pad0 = 0;', ''),
]
if __name__ == '__main__':
    a = sys.argv[1:]; line, bad = translated(); print('\n'.join(bad) or 'translated code: all functions of hooks.h ask, no others'); e = build(O, line=line)
    if e: sys.exit(e)
    names = subprocess.run([str((O / 'wide_test.exe').resolve())], capture_output=True, text=True).stdout.split()
    if a[:1] != ['--mutate']: r = go(O, a or names); print('\n'.join(x[2] for x in r)); sys.exit(1 if bad or any(x[1] for x in r) else 0)
    first, last = (int(a[1]), int(a[2])) if len(a) > 2 else (0, len(MUTANTS))
    def one(i):
        f, old, new = MUTANTS[i]; out = O / f'mutant{i}'; src = out / 'src'; src.mkdir(parents=True, exist_ok=True); l = line or '{}'; t = l if f == 'line' else (SRC / f).read_text(encoding='utf8')
        if t.count(old) != 1: return i, f'{f}: "{old[:60]}" is there {t.count(old)} times', True
        if f == 'line': l = t.replace(old, new)
        for n in ('wide.cpp', 'settings.cpp'): (src / n).write_text(t.replace(old, new) if n == f else (SRC / n).read_text(encoding='utf8'), encoding='utf8', newline='\n')
        e = build(out, src, l); hit = [x[0] for x in go(out, names) if x[1]] if not e else ['the compiler']; shutil.rmtree(out, ignore_errors=True); return i, f'{f}: {old[:60]!r} -> {new[:30]!r}: ' + ('noticed by ' + ' '.join(hit) if hit else 'NOT NOTICED'), not hit
    with ThreadPoolExecutor(6) as ex: r = list(ex.map(one, range(first, min(last, len(MUTANTS)))))
    for i, t, _ in r: print(f'{i:3} {t}')
    print(f'{len(r)} mistakes, {sum(x[2] for x in r)} missed'); sys.exit(any(x[2] for x in r))
