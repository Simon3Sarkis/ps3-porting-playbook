"""Do the tests notice mistakes in "everything in one folder"?  python ../kit/launcher/tests/one_folder.mutants.py RELEASE_FOLDER OUT [NUMBER ...] [RPCS3.7z PS3UPDAT.PUP PACKAGES]      after `build.py program` and, last, `build.py tests`, in the game's folder
Each mistake is put into a copy of one source and linked with the other parts (changed.py), and finder_test, page_test or one_folder_test has to fail; three at a time. RELEASE_FOLDER is only read. With the three files one_folder_test also gets what is missing, from this PC. Nothing goes to the internet"""
import os, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import changed
sys.stdout.reconfigure(encoding='utf-8'); T = Path(__file__).resolve().parent
F, P, W = 'finder', 'page', 'ways'                                    # which test has to notice it
MISTAKES = [(F, 'src/one_folder.cpp', 'if (whole != should)', 'if (whole > should)', 'half a PS3UPDAT.PUP is taken'), (F, 'src/one_folder.cpp', 'if (whole < 32 + at + size)', 'if (whole < 32)', 'half an RPCS3 archive is taken'), (F, 'src/one_folder.cpp', 'if (exe && k.rpcs3.warning && ours)', 'if (false)', 'an untested system software in RPCS3 is used although a tested one lies there'),
    (F, 'src/one_folder.cpp', 'if (v.size() != 1 || up == up.root_path()) return up;', 'return up;', 'a folder in a folder out of the zip: nothing is found above'), (F, 'src/one_folder.cpp', 'if (in_temp(home)) return {};', '', 'started out of a zip: other temporary files are looked through'), (F, 'src/finder.cpp', 'f.walk(home, 6); if', 'if', 'what lies beside the program is not looked at'),
    (F, 'src/finder.cpp', 'static bool same_name(const std::string& label) {', 'static bool same_name(const std::string& label) { return false;', 'the edition from the store is not called by its name'),
    (P, 'src/page.cpp', 'l.system = !k.system.ok && (', 'l.system = (', 'the system software is offered although it is there'), (P, 'src/one_folder.cpp', 'if (std::string why = cannot_unpack_here ? cannot_unpack_here() : ""; !why.empty())', 'if (std::string why; !why.empty())', 'an archive that this Windows cannot open is called right'),
    (W, 'src/prepare.cpp', 'return is_file(t.bin / "VERSION") ?', 'return true ?', 'the program alone out of a zip: a word that helps nobody'), (W, 'src/app.cpp', 'if (!before.at.empty()) { data = data_in(before.at); memory.load();', 'if (!before.at.empty()) {', 'an earlier version is found, and everything is asked again'), (W, 'src/app.cpp', 'not_ours(), x);', '{ "*.log" }, x);', 'the player\'s 13 GB beside the program are copied along'), (W, 'shared/ui/native_setup.cpp', 'if (error.empty() && options_.got) {', 'if (false) {', 'what was downloaded is not used'),
    (W, 'shared/ui/native_setup.cpp', 'rex::path_to_utf8(choices_.install_dir.root_name()),\n                       needed_ > free_', '"C:",\n                       needed_ > free_', 'the free space is said for another drive than that of the folder'),
    (W, 'shared/ui/native_setup.cpp', '!options_.in_place && options_.installed_at.empty() && options_.other_dir', '!options_.in_place && options_.other_dir', 'an update moves to another drive when the room is too little'),
    (W, 'src/app.cpp', 'if (std::string m = in_use(g); !m.empty()) return m;', 'if (std::string m; !m.empty()) return m;', 'files are changed before anybody looks whether the game runs'),
    (W, 'src/app.cpp', 'std::string e = bring_user(data_in(old) / "user", made / "user", x);', 'std::string e;', 'a second installation without the saved games'),
    (W, 'src/prepare.cpp', 'if (when >= u.when) {', 'if (false) {', 'an older saved game takes the place of a newer one'),
    (F, 'src/one_folder.cpp', 'if (best.at.empty() || used > last) {', 'if (best.at.empty()) {', 'the usual place counts, not the installation used last'),
    (F, 'src/one_folder.cpp', 'if (!f) continue; char line[512];', 'if (!f) { fs::remove_all(at, e); continue; } char line[512];', 'what the player has put into Downloaded goes too')]
def one(job):
    i, (test, file, a, b, what) = job; d = out / f'm{i:02}'; env = dict(os.environ, TMX_JOBS='4')
    if bad := PROGRAMS[test].make(d, file, a, b): return i, what, bad
    if test == F: subprocess.run([sys.executable, str(T / 'made_up.py'), str(d / 'fold')], check=True, capture_output=True); line = [str(d / 'finder_test.exe'), str(d / 'fold')]
    else: rel = changed.own_release(d / 'rel', release, d / 'Twisted Metal.exe'); line = [sys.executable, str(T / ('page_test.py' if test == P else 'one_folder_test.py')), str(rel), str(d / 't'), *(['--scales', '100'] if test == P else real)]
    try: r = subprocess.run(line, capture_output=True, text=True, encoding='utf8', errors='replace', env=env, creationflags=changed.LOW, timeout=1500); said = [l[:150] for l in r.stdout.splitlines() if l.startswith(('FAILED', 'WRONG'))][:2]; how = f'noticed: {said}' if said else 'NOT NOTICED' if not r.returncode else 'broke: ' + (r.stdout + r.stderr)[-300:]
    except subprocess.TimeoutExpired: how = 'noticed: it hangs'
    changed.away(d / 'rel'); shutil.rmtree(d, ignore_errors=True); return i, what, how
if __name__ == '__main__':
    release, out = (Path(x).resolve() for x in sys.argv[1:3]); out.mkdir(parents=True, exist_ok=True); only = [int(x) for x in sys.argv[3:] if x.isdigit()]; real = [x for x in sys.argv[3:] if not x.isdigit()]; g = changed.where.need_game(); chosen = [(i, m) for i, m in enumerate(MISTAKES) if not only or i in only]; kinds = sorted({m[0] for _, m in chosen})
    PROGRAMS = {k: changed.Program(g, 'tests/finder_test.exe' if k == F else 'Twisted Metal.exe') for k in kinds}; jobs = [(90 + n, (k, 'src/one_folder.cpp', '', None, f'no mistake ({k})')) for n, k in enumerate(kinds)] + chosen; missed = 0
    with ThreadPoolExecutor(3) as x:
        for i, what, how in x.map(one, jobs): print(f'{i:2} {what}: {how}', flush=True); missed += how != 'NOT NOTICED' if i >= 90 else not how.startswith('noticed')
    print(f'{len(chosen)} mistakes, {missed} not noticed or not tried'); sys.exit(missed != 0)
