"""Do the tests notice mistakes in "everything in one folder"?  python launcher/tests/one_folder.mutants.py RELEASE_FOLDER OUT [NUMBER ...]
Each mistake is put into the sources for a moment, built with 4 jobs, and finder_test, page_test or one_folder_test has to fail. RELEASE_FOLDER: a copy that may be changed (its program is replaced). Nothing real is needed, nothing goes to the internet"""
import os, shutil, subprocess, sys
from pathlib import Path
R = Path(__file__).resolve().parents[1]; O = R.parent / 'build/release'; T = R / 'tests'; EXE = 'Twisted Metal.exe'
F, P, W = 'finder', 'page', 'ways'                                    # which test has to notice it
MISTAKES = [(F, 'src/one_folder.cpp', 'if (whole != should)', 'if (whole > should)', 'half a PS3UPDAT.PUP is taken'), (F, 'src/one_folder.cpp', 'if (whole < 32 + at + size)', 'if (whole < 32)', 'half an RPCS3 archive is taken'), (F, 'src/one_folder.cpp', 'if (program && k.rpcs3.warning && ours)', 'if (false)', 'an untested system software in RPCS3 is used although a tested one lies there'),
    (F, 'src/one_folder.cpp', 'if (v.size() != 1 || up == up.root_path()) return up;', 'return up;', 'a folder in a folder out of the zip: nothing is found above'), (F, 'src/one_folder.cpp', 'if (in_temp(home)) return {};', '', 'started out of a zip: other temporary files are looked through'), (F, 'src/finder.cpp', 'f.walk(home, 6); if', 'if', 'what lies beside the program is not looked at'),
    (F, 'src/finder.cpp', 'k.label.find("TWISTED") != k.label.npos', 'false', 'the edition from the store is not called by its name'),
    (P, 'src/page.cpp', 'c.without[kUpdate] = true; u.fine = true;', 'u.fine = true;', 'without the update nothing can be installed'), (P, 'src/page.cpp', 'l.system = !k.system.ok && (', 'l.system = (', 'the system software is offered although it is there'), (P, 'src/one_folder.cpp', 'if (std::string why = cannot_unpack_here ? cannot_unpack_here() : ""; !why.empty())', 'if (std::string why; !why.empty())', 'an archive that this Windows cannot open is called right'),
    (W, 'src/prepare.cpp', 'return is_file(t.bin / "VERSION") ?', 'return true ?', 'the program alone out of a zip: a word that helps nobody'), (W, 'src/app.cpp', '{ data = before.at / "data"; memory.load(); say(', '{ say(', 'an earlier version is found, and everything is asked again'), (W, 'src/app.cpp', 'not_ours(), x);', '{ "*.log" }, x);', 'the player\'s 13 GB beside the program are copied along'), (W, 'shared/ui/native_setup.cpp', 'if (error.empty() && options_.got) {', 'if (false) {', 'what was downloaded is not used'),
    (W, 'shared/ui/native_setup.cpp', 'rex::path_to_utf8(choices_.install_dir.root_name()),\n                       needed_ > free_', '"C:",\n                       needed_ > free_', 'the free space is said for another drive than that of the folder'),
    (W, 'shared/ui/native_setup.cpp', '!options_.in_place && options_.installed_at.empty() && options_.other_dir', '!options_.in_place && options_.other_dir', 'an update moves to another drive when the room is too little'),
    (W, 'src/app.cpp', 'if (std::string m = in_use(g); !m.empty()) return m;', 'if (std::string m; !m.empty()) return m;', 'files are changed before anybody looks whether the game runs'),
    (W, 'src/app.cpp', 'return bring_user(old / "data/user", made / "user", x);', 'return std::string();', 'a second installation without the saved games'),
    (W, 'src/prepare.cpp', 'if (when >= u.when) {', 'if (false) {', 'an older saved game takes the place of a newer one'),
    (F, 'src/one_folder.cpp', 'if (best.at.empty() || used > last) {', 'if (best.at.empty()) {', 'the usual place counts, not the installation used last'),
    (F, 'src/one_folder.cpp', 'if (!f) continue; char line[512];', 'if (!f) { fs::remove_all(at, e); continue; } char line[512];', 'what the player has put into Downloaded goes too'),
    (W, 'src/prepare.cpp', 'if (x.folder()) { walk(d / x.name, q); continue; }', 'if (x.link()) continue; if (x.folder()) { walk(d / x.name, q); continue; }', 'a saved game behind a link is left out without a word'),
    (W, 'src/prepare.cpp', 'fs::canonical(d, w); if (w) { trouble =', 'fs::canonical(d, w); if (w) return; if (false) { trouble =', 'a link to nowhere is passed over')]
def build(what): return subprocess.run([sys.executable, str(R / 'build.py'), *what, '--input-layer', '--jobs', '4'], capture_output=True, text=True, errors='replace')
def noticed(test, rel, out, real):
    env = dict(os.environ, TMX_JOBS='4')
    if test == F:
        d = out / 'fold'; d.exists() or subprocess.run([sys.executable, str(T / 'made_up.py'), str(d)], check=True, capture_output=True); r = subprocess.run([str(O / 'tests/finder_test.exe'), str(d)], capture_output=True, text=True, errors='replace', env=env)
    else:
        shutil.copy2(O / EXE, rel / EXE); r = subprocess.run([sys.executable, str(T / ('page_test.py' if test == P else 'one_folder_test.py')), str(rel), str(out / test), *(['--scales', '100'] if test == P else real)], capture_output=True, text=True, encoding='utf8', errors='replace', env=env)
    return r.returncode != 0, [l[:150] for l in r.stdout.splitlines() if l.startswith(('FAILED', 'WRONG'))][:2]
if __name__ == '__main__':
    rel, out = (Path(x).resolve() for x in sys.argv[1:3]); out.mkdir(parents=True, exist_ok=True); only = [int(x) for x in sys.argv[3:] if x.isdigit()]; real = [x for x in sys.argv[3:] if not x.isdigit()]; missed = 0
    for i, (test, file, a, b, what) in enumerate(MISTAKES):
        if only and i not in only: continue
        f = R / file; src = f.read_bytes(); s = src.decode('utf8').replace('\r\n', '\n')
        if s.count(a) != 1: print(f'{i} is there {s.count(a)} times: {a[:70]}'); missed += 1; continue
        try:
            f.write_bytes(s.replace(a, b).encode('utf8')); r = build(['tests'] if test == F else ['program'])
            if r.returncode: print(f'{i} does not build: {what}', r.stdout[-300:]); missed += 1; continue
            ok, said = noticed(test, rel, out, real); missed += not ok; print(f'{i} {"noticed" if ok else "NOT NOTICED"}: {what} {said}', flush=True)
        finally: f.write_bytes(src)
    build(['program', 'tests']); shutil.copy2(O / EXE, rel / EXE); print(f'{len(only) or len(MISTAKES)} mistakes, {missed} missed'); sys.exit(missed != 0)
