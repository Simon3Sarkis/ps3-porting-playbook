"""Do the finder's tests notice mistakes? Each one is put into a copy of the source, built, and finder_test has to fail.
  python launcher/tests/planted.py OUT RPCS3_FOLDER PACKAGES      the same for the unpacking of the update (unpack_test). RPCS3_FOLDER is copied for every one, because some of them would write into it
  python launcher/tests/planted.py OUT      (after `build.py tests`; four at a time, under two minutes)"""
import os, re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
sys.stdout.reconfigure(encoding='utf-8')
R = Path(__file__).resolve().parents[1]; O = R.parent / 'build/release'; out = Path(sys.argv[1]).resolve(); sys.path.insert(0, str(R)); src = (R / 'build.py').read_text('utf8')
VS = Path(re.search(r"VS = Path\(r'([^']+)'\)", src)[1]); NINJA = VS / r'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
MISTAKES = [  # file, what stands there, what is put there
    ('finder.cpp', "return kPlaysWithoutUpdate ? ", "return !kPlaysWithoutUpdate ? "),
    ('finder.cpp', "bool ours = f.id == kTitleId", "bool ours = false"), ('finder.cpp', "return x.rank != y.rank ? x.rank > y.rank :", "return x.rank != y.rank ? x.rank < y.rank :"), ('finder.cpp', 'ends(n, L".66600")) { bool', 'ends(n, L".66601")) { bool'), ('finder.cpp', 'if (sounds_right(at)) add(games, at, f, 75', 'if (!sounds_right(at)) add(games, at, f, 75'),
    ('finder.cpp', "inside(t, s) || inside(s, t)", "false"), ('finder.cpp', "if (t.empty() || std::any_of", "if (true || t.empty() || std::any_of"), ('finder.cpp', "if (depth + 1 > limits.depth)", "if (depth > limits.depth)"), ('finder.cpp', "look.folders >= limits.folders", "false"), ('finder.cpp', "look.gone = true; games.clear();", "look.gone = true;"), ('finder.cpp', "if (bad == ERROR_ACCESS_DENIED) look.closed++;", "if (bad == ERROR_ACCESS_DENIED) {}"),
    ('finder.cpp', "if (tell && !tell(utf8(d), look.folders))", "if (tell && (tell(utf8(d), look.folders), false))"), ('finder.cpp', "if (asked || limits.only >= 0) return;", "return;"), ('finder.cpp', "look.key.found.help.empty() ? look.key.found.help", "look.key.found.help.empty() ? std::string()"), ('finder.cpp', "f.games = hand;", ""), ('finder.cpp', "if (disc) game(d, depth);", "if (disc && depth) game(d, depth);"),
    ('packages.cpp', "if (rank || !s.cut.empty()) continue;", "continue;"), ('packages.cpp', "if (!best) { s.missing.push_back(step.version); continue; }", "if (!best) continue;"), ('packages.cpp', "be(&b[6], 2) != 1", "false"), ('packages.cpp', "if (r > rank)", "if (r >= 0)"), ('packages.cpp', "k.title == kTitleId && k.version", "k.version"), ('packages.cpp', "version(q + 6)", "version(q + 4)"), ('packages.cpp', 'if (s.size() < 240 || s.starts_with(L"\\\\\\\\?\\\\")) return s;', "return s;"),
    ('sources.cpp', "listed(s.missing)", 'listed({ s.missing[0] })'), ('sources.cpp', 'return v == "4.92" || v == "4.93";', 'return v == "4.92";'), ('sources.cpp', 'if (!tested_system(d.system)) { f.warning = true;', 'if (!tested_system(d.system)) {'), ('sources.cpp', "get version 4.93 from playstation.com", "get it"), ('sources.cpp', "s != k.bytes)", "s == 1)"), ('sources.cpp', 'tm ? "This is another edition', 'false ? "This is another edition'), ('sources.cpp', "last - at)", "UINT64_MAX)"), ('sources.cpp', "CreateFileW(far_name(p).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0", "CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0")]
env = dict(os.environ); env.update(l.split('=', 1) for l in subprocess.run(f'"{VS / "VC/Auxiliary/Build/vcvars64.bat"}" >nul && set', shell=True, capture_output=True, text=True, cwd=R.parent).stdout.splitlines() if '=' in l); LOW = 0x4000
MISTAKES.append(('packages.cpp', 'else if (std::wstring n = x.name; broken', 'else if (std::wstring n = x.name; false'))
if os.environ.get('TMX_TEST_DECRYPTED'): MISTAKES += [('finder.cpp', 'if (x.rank == 100 && is_rpcs3(x.at)) return &x;', 'if (x.rank == 100) return &x;'), ('finder.cpp', '((unpacks(keys) || !out_key.at.empty()) && packages.size()', '(packages.size()'), ('finder.cpp', 'std::erase_if(keys, [](auto& x) { return !is_rpcs3(x.at); });', ';'), ('finder.cpp', 'else if (any(keys) && any(updates)) return; else {', 'else if (any(keys)) return; else {')]      # they show only with a folder of decrypted files
UNPACK = [('prepare.cpp', 'if (sum != k.sum)', 'if (false)'), ('prepare.cpp', 'L"--headless \\"disc/PS3_GAME/USRDIR/EBOOT.BIN\\""', 'L"--headless \\"" + (disc / "USRDIR/EBOOT.BIN").wstring() + L"\\""'), ('prepare.cpp', '"PS3_DISC.SFB"', '"PS3_DISC.SFX"'), ('prepare.cpp', '++number', '1 + 0 * number'), ('prepare.cpp', 'if (have != k.version)', 'if (false)'), ('prepare.cpp', 'L"RPCS3_CONFIG_DIR="', 'L"RPCS3_CONFIG_DIX="'), ('prepare.cpp', 'if (!knows_own_folder(rpcs3))', 'if (false)'), ('prepare.cpp', 'fs::remove_all(t.data / "build/unpack", e);', '')]
real = [Path(x).resolve() for x in sys.argv[2:4]]; test = 'unpack_test' if real else 'finder_test'; MISTAKES = UNPACK if real else MISTAKES
target = (O / f'tests/{test}.exe').as_posix(); cmds = [l for l in subprocess.run([str(NINJA), '-f', str(O / 'obj/build.ninja'), '-t', 'commands', target], capture_output=True, text=True, cwd=R.parent).stdout.splitlines() if l.strip()]; compiled = {Path(m[1]).name: (c, m[1]) for c in cmds if (m := re.search(r'-Fo"?([^"]+?\.obj)', c))}
if len(compiled) < 5: sys.exit(f'build the tests first ({len(compiled)} parts)')
def do(c): return subprocess.run(c, capture_output=True, text=True, cwd=R.parent, env=env, creationflags=LOW)
def one(job):                                                         # only the changed file is compiled; the other parts are those of the real test
    i, (name, old, new) = job; d = out / f'm{i:02}'; shutil.rmtree(d, ignore_errors=True); L = d / 'launcher'; shutil.copytree(R / 'src', L / 'src'); f = L / 'src' / name; s = f.read_text('utf8'); part = f'ui_{f.stem}.obj'
    if new is not None:
        if old not in s: return i, name, old, 'the place is not there any more'
        f.write_text(s.replace(old, new), 'utf8', newline='')
    c, was = compiled[part]; c = c.replace((R / 'src').as_posix(), (L / 'src').as_posix()).replace(str(R / 'src'), str(L / 'src')).replace(f'{R}/src', f'{L}/src').replace(was, (d / part).as_posix()); r = do(c)
    if r.returncode: return i, name, old, 'not built: ' + (r.stdout + r.stderr)[-600:]
    parts = [(d / part).as_posix() if n == part else o for n, (_, o) in compiled.items()]; exe = d / f'{test}.exe'; link = cmds[-1].replace(target + '"', exe.as_posix() + '"', 1); link = re.sub(r'@\S*".*?"\.rsp|@".*?"\.rsp|@".*?\.rsp"', lambda _: ' '.join(f'"{x}"' for x in parts), link); r = do(link)
    if r.returncode: return i, name, old, 'not linked: ' + (r.stdout + r.stderr)[-600:]
    if real: shutil.copytree(real[0], d / 'rpcs3'); shutil.copy2(O / 'tests/fake_rpcs3.exe', d); (d / 'm').mkdir(); line = [d / 'm', d / 'rpcs3/rpcs3.exe', real[1]]
    else: subprocess.run([sys.executable, str(R / 'tests/made_up.py'), str(d / 'm')], capture_output=True, creationflags=LOW); line = [d / 'm']
    r = subprocess.run([str(exe), *map(str, line)], capture_output=True, text=True, encoding='utf8', errors='replace', timeout=120, creationflags=LOW); failed = [l for l in r.stdout.splitlines() if l.startswith('FAILED')]; [shutil.rmtree(d / x, ignore_errors=True) for x in ('m', 'rpcs3')]
    return i, name, old, f'noticed: {failed[0][:150]}' if failed else f'crashed {r.returncode}' if r.returncode else 'NOT NOTICED'
with ThreadPoolExecutor(4) as x: res = list(x.map(one, enumerate([(MISTAKES[0][0], '', None)] + MISTAKES)))
print('without a mistake:', res[0][3]); bad = res[0][3] != 'NOT NOTICED'
for i, name, old, what in res[1:]: print(f'{i:2} {name}: {old[:60]!r}: {what}'); bad += not what.startswith(('noticed', 'crashed'))
print(f'{len(res) - 1} mistakes, {bad} not noticed or not tried'); sys.exit(bool(bad))
