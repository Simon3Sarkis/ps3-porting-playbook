"""The trophies:  python tests/trophies/run.py [--mutants] [--out FOLDER]
channel_test: the channel to RecompLauncher against a pretended launcher. page_test: the page TROPHIES and the message, with the player's own copy in game/ (only read); it writes pictures into the folder.
--mutants: plants a mistake at a time in a copy of the source; each must be found."""
import os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
P = Path(__file__).resolve().parents[2]; a = sys.argv[1:]; O = Path(a[a.index('--out') + 1]) if '--out' in a else P / 'build/tests/trophies'; R = P / 'runtime/src'; T = Path(__file__).resolve().parent; O.mkdir(parents=True, exist_ok=True)
VS = Path(r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools'); B = VS / r'VC\Tools\Llvm\x64\bin'
env = dict(os.environ); env.update(l.split('=', 1) for l in subprocess.run(f'"{VS / "VC/Auxiliary/Build/vcvars64.bat"}" >nul && set', shell=True, capture_output=True, text=True).stdout.splitlines() if '=' in l)
KINDS = {'channel': (['launcher_channel'], [], 'channel_test'), 'page': (['trophies_page', 'trophies_game', 'png_read', 'programs', 'menu_book', 'menu_texts'], ['pc_settings', 'options'], 'page_test')}
def cc(f, folder, first=()):
    o = folder / (Path(f).stem + '.obj'); r = subprocess.run([str(B / 'clang-cl.exe'), '-nologo', '-std:c++20', '-O1', '-EHsc', '-W0', '-arch:AVX2', '-D_CRT_SECURE_NO_WARNINGS', '-DNOMINMAX', '-DTMX_INPUT_LAYER=1', '-DTMX_OVERLAY=1', *[f'-I{x}' for x in first], f'-I{R}', f'-I{P / "runtime/include"}', f'-I{P / "launcher/src"}', f'-I{P / "launcher/shared"}', f'-I{P / "launcher"}', f'-I{P / "third_party"}', f'-I{P / "launcher/third_party/sdl3/include"}', f'-I{P / "launcher/third_party/imgui"}', '-c', str(f), f'-Fo{o}'], env=env, capture_output=True, text=True)
    if r.returncode: raise RuntimeError(r.stdout + r.stderr)
    return o
def link(exe, objs):
    r = subprocess.run([str(B / 'lld-link.exe'), '-nologo', f'-out:{exe}', '-subsystem:console', *map(str, objs), 'user32.lib', 'gdi32.lib', 'shell32.lib', 'ole32.lib', 'advapi32.lib', 'dxgi.lib'], env=env, capture_output=True, text=True)
    if r.returncode: raise RuntimeError(r.stdout + r.stderr)
    return exe
def run(exe, folder):
    try: r = subprocess.run([str(exe), str(folder), str(P / 'game')], capture_output=True, text=True, timeout=90, errors='replace'); return r.returncode, r.stdout.strip()
    except subprocess.TimeoutExpired: return 99, 'does not end'
MUTANTS = [  # file, what is there, what it becomes, who has to find it
    ('launcher_channel.cpp', "if (t.kind == Told::TROPHY) t.sent = false;", "(void)t;", 'channel'), ('launcher_channel.cpp', "for (auto& t : told) if (t.kind == Told::TROPHY) t.sent = false;", "for (auto& t : told) t.sent = false;", 'channel'),
    ('launcher_channel.cpp', "if (o.kind == Told::TROPHY && o.number == t.number && o.word == t.word) return;", "", 'channel'), ('launcher_channel.cpp', "if (o.kind == Told::CASUAL && o.word == t.word) return;", "", 'channel'), ('launcher_channel.cpp', "t.sent = true; s += text_of(t);", "s += text_of(t);", 'channel'),
    ('launcher_channel.cpp', ',\\"earlier\\":true}\\n', '}\\n', 'channel'), ('launcher_channel.cpp', "depth++; if (depth > 1) wants = false;", "wants = false;", 'channel'), ('launcher_channel.cpp', "if (depth != 1) break;", "", 'channel'), ('launcher_channel.cpp', "case ',': if (depth == 1) wants = false; break;", "", 'channel'),
    ('launcher_channel.cpp', "for (int misses = 0; running;) {", "for (int misses = 0; running;) { if (misses) break;", 'channel'), ('launcher_channel.cpp', "return on_line && shows;", "return on_line;", 'channel'),
    ('launcher_channel.cpp', "string came, goes = hello() + names(), answer;", "string came, goes, answer;", 'channel'), ('launcher_channel.cpp', "goes = hello() + names(), answer;", "goes = hello(), answer;", 'channel'), ('launcher_channel.cpp', "n.points <= 5 ? 10 : n.points * 2", "n.points", 'channel'), ('launcher_channel.cpp', "line->rest(misses < TRIES ? AGAIN : SELDOM); continue;", "return;", 'channel'),
    ('launcher_channel.cpp', "o += '\\\\'; o += c;", "o += c;", 'channel'), ('launcher_channel.cpp', "line->wake(); talker->join();", "talker->join();", 'channel'),
    ('launcher_channel.cpp', "&& o.word == t.word) return; if (t.kind == Told::CASUAL)", ") return; if (t.kind == Told::CASUAL)", 'channel'), ('launcher_channel.cpp', "!running && (!e || !*e)", "!running", 'channel'),
    ('trophies_page.cpp', "t.secret ? tr(\"Secret trophy\") : cut(t.name)", "cut(t.name)", 'page'), ('trophies_page.cpp', "if (!t.secret) c->picture", "c->picture", 'page'), ('trophies_page.cpp', "if (t.when > 1) l.value", "l.value", 'page'), ('trophies_page.cpp', "const bool lost = !t.when && (", "const bool lost = (", 'page'),
    ('trophies_page.cpp', "|| t.grade == 'P');", ");", 'page'), ('trophies_page.cpp', "seen && time - seen < 0.25 ? now : nullptr", "now", 'page'), ('trophies_page.cpp', "if (!t.when) for (auto& x : c->picture.px)", "for (auto& x : c->picture.px)", 'page'), ('trophies_page.cpp', "(cut(t.name) == t.name ? \"\" : sentence(t.name) + \"  \")", "string()", 'page'),
    ('trophies_page.cpp', "return id == \"trophies\" ? page() : more ? more(id, match) : More{};", "return page();", 'page'), ('trophies_page.cpp', "(news ? news() : 0u) * 31u + trophies::news()", "(news ? news() : 0u)", 'page'), ('menu_book.cpp', "if (out.more_on_top) for", "if (false) for", 'page'), ('trophies_game.cpp', "case 27: ", "", 'page'), ('trophies_game.cpp', "% 4 * 448", "% 4 * 440", 'page'), ('trophies_game.cpp', "if (views != 2 && views != 4) return {};", "", 'page'), ('trophies_game.cpp', "if (cars < 2) return {};", "", 'page'),
    ('png_read.cpp', "da <= db && da <= dc ? a", "da <= db && da < dc ? a", 'page'), ('png_read.cpp', "else if (how == 3) g = (a + b) / 2;", "else if (how == 3) g = a;", 'page'), ('png_read.cpp', "sum[b] += (float)(c >> 8 * b & 255) * a / 255;", "sum[b] += (float)(c >> 8 * b & 255) * k;", 'page'),
]
def build(kind, folder, swap=None):
    parts, own, test = KINDS[kind]; folder.mkdir(parents=True, exist_ok=True); objs = []
    for f, base in [(x, R) for x in parts] + [(x, P / 'launcher/src') for x in own] + [(test, T)]:
        if swap and swap[0] == f + '.cpp': (folder / swap[0]).write_text(swap[1], encoding='utf8'); objs.append(cc(folder / swap[0], folder))
        elif swap: objs.append(O / kind / (f + '.obj'))
        else: objs.append(cc(base / (f + '.cpp'), folder))
    return link(folder / f'{kind}.exe', objs)
def main():
    bad = 0; kinds = [k for k in KINDS if (T / (KINDS[k][2] + '.cpp')).exists()]
    for k in kinds: c, s = run(build(k, O / k), O / k); print(f'{k}: {s} (exit {c})', flush=True); bad += c != 0
    if '--mutants' in a and not bad:
        def one(i):
            f, x, y, k = MUTANTS[i]; s = (R / f).read_text(encoding='utf8')
            if s.count(x) != 1: return f'{i}: text found {s.count(x)} times: {x[:60]}', False
            try: c, said = run(build(k, O / f'm{i}', (f, s.replace(x, y))), O / f'm{i}')
            except RuntimeError as e: return f'{i}: does not compile: {str(e)[:200]}', False
            return f'{i}: {"found" if c else "NOT FOUND"}: {x[:70]}', c != 0
        with ThreadPoolExecutor(2) as ex: r = list(ex.map(one, [i for i, m in enumerate(MUTANTS) if m[3]]))
        for t, ok in r: print(('   ' if ok else '!! ') + t); bad += not ok
        print(f'{sum(ok for _, ok in r)} of {len(r)} mistakes found')
    return bad
if __name__ == '__main__': sys.exit(bool(main()))
