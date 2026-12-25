"""The tests of PC SETTINGS that need no game running:  python ../kit/tests/menus/run.py [--mutants] [--out FOLDER] [--sdl FOLDER]
menu_book_test: pages, questions, keys, defaults, with the real table of settings. menu_movie_test: the changed movie from the player's own copy (game/, only read), all languages that are there.
menu_texts_test: the French and Spanish words, with the real table of settings. menu_keys_test: keys and mouse in menus whoever drives with them, with the real input layer and pretended controllers (--sdl: the folder with include/ and SDL3-static.lib).
--mutants: plants a mistake at a time in a copy of the source; each must be found. Takes about half a minute."""
import os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools')); import game_file, where; K = where.KIT; P = where.need_game(); game_file.make(P); a = sys.argv[1:]; O = Path(a[a.index('--out') + 1]) if '--out' in a else P / 'build/tests/menus'; R = where.sources(K, P / 'src'); L = K / 'launcher'; T = Path(__file__).resolve().parent; SDL = Path(a[a.index('--sdl') + 1]) if '--sdl' in a else L / 'third_party/sdl3'
env = dict(os.environ); env.update(l.split('=', 1) for l in subprocess.run(f'"{where.VCVARS}" >nul && set', shell=True, capture_output=True, text=True).stdout.splitlines() if '=' in l)
MOVIES = [f for f in [P / 'game/update/USRDIR/ui/gfx/ui.gfx', *(P / 'game/disc/PS3_GAME/USRDIR/ui/gfx').glob('ui*.gfx')] if f.exists()]
if '--movies' in a: MOVIES = [f for d in a[a.index('--movies') + 1].split('|') for f in Path(d).rglob('ui*.gfx')]
def cc(folder, f, first=()):
    o = folder / (Path(f).stem + '.obj'); r = subprocess.run([str(where.CLANG_CL), '-nologo', '-std:c++20', '-O1', '-EHsc', '-W0', '-arch:AVX2', '-D_CRT_SECURE_NO_WARNINGS', '-DNOMINMAX', '-DTMX_INPUT_LAYER=1', '-DTMX_OVERLAY=1', *[f'-I{x}' for x in first], '-c', str(f), f'-Fo{o}', f'-I{SDL / "include"}', *R.includes, f'-I{P}', f'-I{K / "runtime/include"}', f'-I{L / "src"}', f'-I{L}', f'-I{L / "shared"}', f'-I{L / "third_party/imgui"}'], env=env, capture_output=True, text=True)
    if r.returncode: raise RuntimeError(r.stdout + r.stderr)
    return o
def link(exe, objs):
    r = subprocess.run([str(where.LLD_LINK), '-nologo', f'-out:{exe}', '-subsystem:console', *map(str, objs), 'user32.lib', 'gdi32.lib', 'shell32.lib', 'ole32.lib', 'advapi32.lib', 'dxgi.lib', *(['setupapi.lib', 'winmm.lib', 'imm32.lib', 'version.lib', 'oleaut32.lib', 'cfgmgr32.lib', str(SDL / 'SDL3-static.lib')] if Path(exe).stem == 'keys' else [])], env=env, capture_output=True, text=True)
    if r.returncode: raise RuntimeError(r.stdout + r.stderr)
def build(kind, src, folder, shared):
    folder.mkdir(parents=True, exist_ok=True); exe = folder / f'{kind}.exe'; link(exe, [cc(folder, src), *shared[kind]]); return exe
def run(kind, exe):                                                   # (ok, what it said)
    def one(args):
        try: r = subprocess.run([str(exe), *args], capture_output=True, text=True, timeout=60); return r.returncode, r.stdout
        except subprocess.TimeoutExpired: return 99, 'does not end'
    q = [one([str(f)]) for f in MOVIES] if kind == 'movie' else [one([str(exe.parent)])]; return all(not c for c, _ in q), '\n'.join(f'{s.strip()} (exit {c})' for c, s in q)
MUTANTS = {'book': [                                                  # what is in menu_book.cpp, what it becomes
    ('if (r.page == "Audio") return "SOUND";', ''), ('if (r.key == "overlay" ||', 'if (r.key == "overlay") return ""; if ('), ('until = now + SECONDS', 'until = now + 99'),
    ('if (!yes) for (auto& [k, v] : before) pc::set_value(k, v); before.clear(); if (!out.check_file', 'before.clear(); if (!out.check_file'), ('if (!any) { remove(out.check_file.c_str()); return; }', ''), ('return top == 100 ? now : -1;', 'return now;'),
    ('w == EXIT || w == ALL_DEFAULTS || w == SURE ? 1 : 0', '0'), ('if (!match) return leave_for(i.kind);', 'return leave_for(i.kind);'), ('if (w == SURE) return yes ? leave_for(asked) : back();', 'if (w == SURE) return leave_for(asked);'), ('asked = i.kind;', ''),
    ('return t + star;', 'return t;'), ('t.resize(t.find_last_not_of(\' \', a - 1) + 1);', ';'), (' || ((unsigned char)t[n] & 0xC0) == 0x80)) k +=', ')) k +='), ('l.value += " *";', ';'), ('(at.focus + (p == Press::UP ? n - 1 : 1)) % n', '(at.focus + 1) % n') , ('k == 27 ||', 'k == 28 ||'), ('if (bar && (to < 0 || to >= n)) return Did::NOTHING;', ''), ('if (at.page == "KEYS") pc::defaults("Keys");', ''), ('add = !k.empty();', 'add = false;'),
    ('if (stack.empty() || waiting) return Did::NOTHING; refused.clear(); Place& at', 'if (stack.empty()) return Did::NOTHING; refused.clear(); Place& at'), ('return change(p == Press::LEFT ? -1 : 1);', 'return change(1);'),
    ('if (k.size() >= (size_t)MOST_KEYS)', 'if (k.size() > (size_t)MOST_KEYS)'), ('v.size() < (size_t)MOST_KEYS;', 'v.size() < 9;'), ('else if (of_the_window(k))', 'else if (false)'), ('key == 0x7A', 'key == 0x7B'), ('k == CANCELLED ||', ''), ('if (!k && now < waiting_until) return false;', 'if (!k) return false;'), ('waiting_until = now + WAITING', 'waiting_until = now + 99'), ('refused = tr(kNotSaved); build(); return true;', 'return false;'), ('_stricmp(k.c_str(), "none")', 'true'), ('value.empty() ? tr("None") : value', 'false ? value : value'), ('out.key_label ? out.key_label(k) : k', 'k'), ('if (!ok && k == RESTART && pc::started())', 'if (false)'), ('int how = out.saved(); if (!how) return false;', 'int how = out.saved();')],
 'movie': [                                                           # the same for menu_movie.cpp
    ('page = last + 1, note = last + 2', 'page = last, note = last + 2'), ('if (depth != title.depth && depth != legend.depth) continue;', ''), ('"PcBtn"', '"MoviesBtn"'), ('"btn4"', '"btn3"'), ('for (int i = 0; i < kRows; i++) {                             //', 'for (int i = 0; i < kRows - 1; i++) {                             //'),
    ('u32 n = (u32)w.d.size(); for', 'u32 n = (u32)w.d.size() - 8; for'), ('memcpy(&b[i], kPage, sizeof kPage); told = true;', 'told = true;'), ('if (&t == after) w.raw(made.d.data(), made.d.size());', ''), ('for (int down : { 0, 1 })', 'for (int down : { 0 })'), ('else w.raw(&d[t.at], t.body + t.n - t.at); if (&t == after)', 'else if (t.code != 37) w.raw(&d[t.at], t.body + t.n - t.at); if (&t == after)'), ('for (u32 v : { 0, 0, 0, 178 })', 'for (u32 v : { 0, 0, 0, 0 })'), ('parts.push_back({ Place::put(89, shade, "shade"', 'if (false) parts.push_back({ Place::put(89, shade, "shade"')],
 'texts': [                                                           # menu_texts.cpp
    ('case LANG_FRENCH: return FRENCH;', ''), ('if (!_stricmp(setting, "english")) return ENGLISH;', ''), ('return string(l == FRENCH ? t.fr : t.es);', 'return string(t.fr);'), ('else if (c == 0xC5 && n == 0x93) r[i + 1] = (char)0x92;', ''), ('n != 0xB7', 'true'), ('"PAR DÉFAUT", "PREDETERMINADO"', '"PAR DÉFAUT", ""'), ('"%1 ou %2"', '"%1 ou"'), ('{ "Bloom", "Halos lumineux", "Resplandor" }, ', ''), ('i += x.size(); }', '}')],
 'keys': [                                                            # input.cpp: where the keys go
    ('if (!host.menu) return { k, true };', 'return { k, true };'), ('return host.menu && (!p || (int)p == keys_lead);', 'return false;'), ('r = { lead, false };', 'r = { lead, true };'), ('if (k < 0 || (m && !(m >> k & 1)))', 'if (k < 0)'), ('go.all || x == T_PAUSE', 'go.all'), ('if (keyboard && go.all && (keys.dx', 'if (keyboard && (keys.dx'), ('host.menu && p < 0 && lost[keys_lead]', 'false'), ('host.menu && p < 0 && lost[keys_lead]', 'host.menu && lost[keys_lead]'),
    ('if (!stands_in(p)) if (!keys_at(p))', 'if (!keys_at(p))'), ('menu != keys_menu || (int)port != keys_were', 'false'), ('keys.down[code] = keys.spent[code] = true; return; }', 'return; }'), ('if (gone) { lost[p] = true;', 'if (false) { lost[p] = true;'), ('if (!gone && !keys_at((uint32_t)p)) return;', 'if (!keys_at((uint32_t)p)) return;'), ('d == -1 && keys_port() >= 0', 'd == -1 && config.keyboard_port >= 0')]}
WORDS = [R / 'game_file.cpp', P / 'build/made/game_text.cpp']      # what stands in game.txt
SOURCE = {'book': R / 'menu_book.cpp', 'movie': R / 'menu_movie.cpp', 'texts': R / 'menu_texts.cpp', 'keys': R / 'input.cpp'}
def mutant(kind, k, old, new, shared):
    t = SOURCE[kind].read_text(encoding='utf8')
    if t.count(old) != 1: return f'{kind} {k}: its place is there {t.count(old)} times: {old[:60]}'
    folder = O / f'{kind}{k}'; folder.mkdir(parents=True, exist_ok=True); src = folder / f'{SOURCE[kind].stem}_x.cpp'; src.write_text(t.replace(old, new).replace('"../../launcher/src/pc_settings.h"', f'"{(L / "src/pc_settings.h").as_posix()}"'), encoding='utf8')
    try: exe = build(kind, src, folder, shared)
    except RuntimeError as x: return f'{kind} {k} does not compile: {old[:70]}\n{str(x)[:300]}'
    ok, said = run(kind, exe); return f'{kind} {k} NOT FOUND: {old[:70]}  ->  {new[:40]}' if ok else ''
if __name__ == '__main__':
    base = O / 'shared'; base.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(6) as pool:
        f = {k: [pool.submit(cc, base, x) for x in v] for k, v in {'book': [T / 'menu_book_test.cpp', R / 'menu_texts.cpp', L / 'src/pc_settings.cpp', L / 'src/options.cpp', *WORDS], 'movie': [T / 'menu_movie_test.cpp', R / 'button_pictures.cpp', *WORDS], 'texts': [T / 'menu_texts_test.cpp', L / 'src/pc_settings.cpp', L / 'src/options.cpp', *WORDS], 'keys': [T / 'menu_keys_test.cpp', R / 'input_options.cpp', R / 'input_devices.cpp']}.items()}; shared = {k: [x.result() for x in v] for k, v in f.items()}; bad = 0
        for kind in SOURCE:
            ok, said = run(kind, build(kind, SOURCE[kind], O / kind, shared)); bad += not ok; print(f'{"PASS" if ok else "FAIL"} menu_{kind}_test\n{said}')
        if not MOVIES: bad += 1; print('FAIL: no ui*.gfx was found, the movie was not tested')
        if '--mutants' in a and not bad:
            q = [pool.submit(mutant, kind, k, *m, shared) for kind, v in MUTANTS.items() for k, m in enumerate(v)]; r = [x.result() for x in q]; bad = [x for x in r if x]; print('\n'.join(bad)); print(f'{len(r) - len(bad)} of {len(r)} planted mistakes were found'); bad = len(bad)
    sys.exit(bool(bad))
