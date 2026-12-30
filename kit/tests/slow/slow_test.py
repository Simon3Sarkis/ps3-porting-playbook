"""The slowest places (runtime/src/slow_list.cpp): python tests/slow/slow_test.py [--mutate]
A made-up game with pictures of chosen lengths: what counts, what is slow with a limit of 30, 60 and none and on slow PCs, stutters, places that are one, two starts, another version or card, damaged files; then tools/slow_places.py with files made here,
and a report of a made-up player with the list in it. On Linux (WSL too) with clang 20 the same, with the runtime's parts for Linux: python3 tests/slow/slow_test.py
No window, no graphics card. --mutate plants mistakes; every one has to be noticed."""
import os, re, subprocess, sys, tempfile, zipfile
from pathlib import Path
H = Path(__file__).resolve().parent; K = H.parents[1]; sys.path.insert(0, str(K / 'tools')); import where
S = (K / 'runtime/src/slow_list.cpp').read_text('utf8')
LINUX = sys.platform != 'win32'; L = '/usr/lib/llvm-20/bin/clang++'; LF = ['-std=c++20', '-O1', '-fms-extensions', '-fno-strict-aliasing', '-stdlib=libc++', '-march=haswell', *(f'-I{K / x}' for x in ('runtime/linux/include', 'runtime/include', 'runtime/src', 'third_party', 'launcher/shared')), '-w']
def built(t, name, *files):                                            # the program NAME out of FILES, or its errors
    if LINUX: c = [L, *LF, *map(str, files), '-static-libstdc++', '-fuse-ld=lld-20', '-Wl,--gc-sections', '-o', str(t / f'{name}.exe'), '-lpthread', '-ldl', '-lm']
    else: c = [str(where.CLANG_CL), '-nologo', '-std:c++20', '-O1', '-EHsc', '-w', '-arch:AVX2', '-D_CRT_SECURE_NO_WARNINGS', '-DNOMINMAX', '-DUNICODE', '-D_UNICODE', *(f'-I{K / x}' for x in ('runtime/src', 'runtime/include', 'third_party', 'launcher/shared')), *map(str, files), f'-Fo{t}/', f'-Fe{t / name}.exe']
    r = subprocess.run(c, capture_output=True, text=True, errors='replace')
    if r.returncode: sys.exit((r.stdout + r.stderr)[:3000])
    return str(t / f'{name}.exe')
LIST = 'The slowest places of Boat on this PC\nx\nslow places 2; version 1.0; card Card A\nplayed 60 s in 1 start\n\nSlow places, the slowest first:\n1. level Annabelle | at 1.0 2.0 3.0 | looks 9 | 50.0 a second, usual 200 | longest 30 ms | held back by the card | game 1.0, drawing 2.0, waits for the card 0.5, card 9.0 ms | 900 draws | scene 1920x1080, shown 1920x1080 | no upscaler | settings 0A1F | no limit | slow in 3 of 4 s\n'
def report(t):                                                         # what is in the .zip, and that the player's name is not
    here = [K / 'runtime/linux' / f'{n}.cpp' for n in ('files', 'text', 'threads', 'locks', 'memory', 'clocks')] if LINUX else []; exe = built(t, 'report', H / 'report_main.cpp', K / 'launcher/src/report.cpp', K / 'launcher/src/options.cpp', *here); d = t / 'player'; (d / 'user').mkdir(parents=True); (d / 'user/slow_places.txt').write_text(LIST, 'utf8', newline='\n')
    r = subprocess.run([exe, str(d), str(t / 'out')], capture_output=True, text=True, errors='replace', timeout=60, env={**os.environ, **({'TMX_USER': str(d / 'user')} if LINUX else {})}); z = list((t / 'out').glob('*.zip')); x = zipfile.ZipFile(z[0]) if z else None; s = x.read('slow_places.txt').decode() if x and 'slow_places.txt' in x.namelist() else ''
    told = [('the list is not in the report: ' + r.stdout + r.stderr, not s), ('not shown to the player', 'slow_places.txt: The slowest places' not in r.stdout or 'slow_places.txt: The slowest places' not in (x.read('about.txt').decode() if x else '')), ('a name stayed in it', 'nnabelle' in s), ('changed: ' + s, re.sub(r'level .*? \|', 'level |', s, 1) != LIST.replace('level Annabelle |', 'level |'))]
    for what, bad in told:
        if bad: print('BAD report:', what)
    print(f'the report: {sum(not b for _, b in told)} of {len(told)} right'); return any(b for _, b in told)
def test(t, source):
    (t / 'slow_list.cpp').write_text(source, 'utf8'); built(t, 'slow', t / 'slow_list.cpp', H / 'slow_test.cpp')
    try: r = subprocess.run([str(t / 'slow.exe')], capture_output=True, text=True, errors='replace', timeout=60)
    except subprocess.TimeoutExpired: return False, 'it hangs'
    return r.returncode == 0, r.stdout.strip()
MISTAKES = [('kNear = 12', 'kNear = 5'), ('kNear = 12', 'kNear = 40'), ('kAfterLevel = 8000000', 'kAfterLevel = 1000000'), ('kAfterPause = 3000000', 'kAfterPause = 0'), ('c.us - moved > 400000', 'c.us - moved > 90000'), ('(c.held - b.held) * 2 > t)', 'false)'), ('for (auto& s : p.early)', 'if (false) for (auto& s : p.early)'), ('kFrozen = 3000000', 'kFrozen = 9000000'), ('f < .93 * limit', 'f < .8 * limit'), ('f < .75 * u;', 'f < .9 * u;'), ('(u <= 0 || u >= kConsole || f < .9 * u)', 'true'),
    ('    if (s.limited) return; auto&', '    auto&'), ('o.limited = wish;', 'o.limited = held > all / 2;'), ('if (score(now) < score(*i))', 'if (true)'), ('plays = l.plays && l.front && !l.film', 'plays = l.plays && !l.film'), ('plays = l.plays && l.front && !l.film', 'plays = l.plays && l.front'), ('(l.noted != noted || jumped)', 'jumped'), ('(l.noted != noted || jumped)', '(l.noted != noted)'),
    ('if (stalled) doubt = true,', 'if (false) doubt = true,'), ('if (!plays && !news && l.front && !l.film && !l.paused)', 'if (!plays)'), ('doubt && c.us < doubt_until', 'doubt'), ('+ s.size.up; }\nstd', '; }\nstd'), ('s.size.shown_width, s.size.shown_height, s.settings) +', 's.size.shown_width, s.size.shown_height, 0) +'), ('unplaced++ >= kUnplaced) continue;', 'false) continue;'), ('return !p->s.spot.there && unplaced++ >= kUnplaced;', 'return false;'), ('a.start == b.start && ', ''), ('now.card_told ? card / k : -1', 'card / k'), ('now.vsync ? UNCLEAR : CARD :', 'CARD :'), ('c.us < calm || stands', 'c.us < calm'),
    ('all -= l, m--, ', ''), ('+ plain(version, 40) + "; card " + plain(card, 80); int', '+ plain(version, 40) + "; card " + plain(card, 80); a_card(all, card); int'), ('r.starts = y + 1', 'r.starts = y'), ('v.size() < kPlaces && of[', 'v.size() < kPlaces && !of['), ('g.counted = std::min(x, kRemembered)', 'g.counted = 0'), ("c == '\\\\' ? ' '", "false ? ' '"), ('now.plays == 2 ? 200u : 60u', '60u'), ('now.plays == 2 ? 200u : 60u', 'now.plays == 2 ? 200u : 0u')]
if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='tmx_slow_') as t:
        t = Path(t); ok, said = test(t, S); print(said)
        if not ok: sys.exit(1)
        r = subprocess.run([sys.executable, str(K / 'tools/slow_places.py'), '--test', str(t / 'slow.exe')], capture_output=True, text=True, errors='replace'); print((r.stdout + r.stderr).strip()[-600:]); bad = r.returncode != 0 or report(t)
        if '--mutate' in sys.argv:
            n = 0
            for a, b in MISTAKES:
                if a not in S: print('NOT IN THE SOURCE:', a); bad = True; continue
                x = S.replace(a, b, 1)
                if 'a_card(' in b: x = x.replace('static std::vector<std::string> cut(', 'static void a_card(const std::string& all, std::string& card) { const size_t k = all.find("; card "); if (k != all.npos) card = all.substr(k + 7, all.find(\'\\n\', k) - k - 7); }\nstatic std::vector<std::string> cut(', 1).replace('const std::string head = std::string(kHead) + "; version " + plain(version, 40) + "; card " + plain(card, 80); a_card(all, card);', 'a_card(all, card); const std::string head = std::string(kHead) + "; version " + plain(version, 40) + "; card " + plain(card, 80);', 1)
                if test(t, x)[0]: print('NOT NOTICED:', a, '->', b); bad = True
                else: n += 1
            print(f'{n} of {len(MISTAKES)} planted mistakes noticed')
        sys.exit(bad)
