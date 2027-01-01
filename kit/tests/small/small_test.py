"""Pieces of the runtime that depend on what game.txt says, tried without a game and without the program: python tests/small/small_test.py [--mutate]
A made-up game with an update, one without, and one of two programs: where /app_home and the update lie, what a game hears about itself, the line at the start of the log, the room for the imports of libraries, and that shaders
are looked for in all programs. small.cpp stands in for the rest of the runtime. No window, no graphics card; one compiler at a time. --mutate plants mistakes; every one has to be noticed."""
import ctypes, os, re, struct, subprocess, sys, tempfile
from pathlib import Path
H = Path(__file__).resolve().parent; K = H.parents[1]; sys.path.insert(0, str(K / 'tools')); import game_file, where; good = (K / 'tests/game_file/good.txt').read_text('utf8')
F = ['-nologo', '-std:c++20', '-O1', '-EHsc', '-arch:AVX2', '-D_CRT_SECURE_NO_WARNINGS', '-w']; FILES = ['files', 'services', 'tape', 'modules', 'brings', 'programs', 'game_file', 'handover', 'tricks']; checks = failed = 0; quiet = False
def cc(src, obj, *more):
    r = subprocess.run([str(where.CLANG_CL), *F, *(f'-I{x}' for x in (*more, K / 'runtime/src', K / 'runtime/include', K / 'third_party')), '-c', str(src), f'-Fo{obj}'], capture_output=True, text=True, errors='replace')
    if r.returncode: sys.exit(f'{src}: ' + (r.stdout + r.stderr)[:2000])
def right(ok, what):
    global checks, failed; checks += 1
    if not ok:
        failed += 1
        if not quiet: print('BAD', what)
def sfo(title_id):                                                     # a PARAM.SFO with a text and a number
    keys = b'PARENTAL_LEVEL\0TITLE_ID\0'; keys += b'\0' * (-len(keys) % 4); data = struct.pack('<I', 5) + title_id.encode() + b'\0'; at = 20 + 32; return b'\0PSF' + struct.pack('<4I', 0x101, at, at + len(keys), 2) + struct.pack('<2H3I', 0, 0x404, 4, 4, 0) + struct.pack('<2H3I', 15, 0x204, 10, 12, 4) + keys + data
def shader(first):                                                    # the smallest fragment program that counts as one, in the middle of other bytes
    return b'\x7fELF' + b'x' * 77 + b'CGB\0' + bytes(4) + struct.pack('>H', 16) + b'\x01\x03' + bytes(20) + bytes([first]) + bytes(15) + b'y' * 40
def games(t):
    update = good.replace('start = /dev_bdvd/PS3_GAME/USRDIR/EBOOT.BIN', 'start = /dev_hdd0/game/ABCD12345/USRDIR/EBOOT.BIN') + '[update]\nversion = 01.23\n'; two = good.replace('USRDIR/sea.self\n', 'USRDIR/deep/sea.self\n', 1); assert two != good; second = list(re.finditer(r'(?m)^\[program \w+\]', good))[1].start(); one = good[:second] + good[good.index('\n[', second) + 1:]
    for name, text, natives in (('update', update, 1), ('without', good, 0), ('two', two, 0), ('one', one, 0)):
        d = t / name; d.mkdir(); text = text.replace('[spu]\n', '[spu]\nnatives = natives.txt\n') if natives else text
        for f, x in (('game.txt', text), ('hooks_sea.txt', '1\n2 ; b\n'), ('patches_sea.txt', '3 x\n'), ('states_sea.inc', ''), ('natives.txt', f'a.bin {"0" * 40} 10 spu_one changes 5 reads 6\n')): (d / f).write_text(x, 'utf8')
        game_file.make(d, d / 'made'); (d / 'game/disc/PS3_GAME').mkdir(parents=True); (d / 'game/update').mkdir(); (d / 'exe/game').mkdir(parents=True); (d / 'game/disc/PS3_GAME/PARAM.SFO').write_bytes(sfo('DISC00001')); (d / 'exe/game/EBOOT.elf').write_bytes(shader(0x11)); (d / 'exe/game/sea.elf').write_bytes(shader(0x22))
        if name == 'update': (d / 'game/update/PARAM.SFO').write_bytes(sfo('UPDA00001'))
def build(t, objects, changed=()):                                     # what depends on the game (its text, its loops) is compiled for each of the games
    for d in ('update', 'without', 'two', 'one'):
        o = [t / f'{f}.obj' for f in FILES if f not in ('brings', *(c.stem for c in changed))]
        for c in changed: cc(c, t / d / f'{c.stem}_m.obj', t / d / 'made'); o.append(t / d / f'{c.stem}_m.obj')
        if not any(c.stem == 'brings' for c in changed):
            if objects: cc(K / 'runtime/src/brings.cpp', t / d / 'brings.obj', t / d / 'made')
            o.append(t / d / 'brings.obj')
        if objects: cc(H / 'small.cpp', t / d / 'small.obj', t / d / 'made'); cc(t / d / 'made/game_text.cpp', t / d / 'game_text.obj')
        r = subprocess.run([str(where.CLANG_CL), '-nologo', *map(str, o), str(t / d / 'small.obj'), str(t / d / 'game_text.obj'), f'-Fe{t / d / "small.exe"}'], capture_output=True, text=True, errors='replace')
        if r.returncode: sys.exit('link: ' + (r.stdout + r.stderr)[:2000])
def run(t, game, *a, program=0): r = subprocess.run([str(t / game / 'small.exe'), *map(str, a)], cwd=t / game, capture_output=True, text=True, errors='replace', timeout=20, env={**{k: v for k, v in os.environ.items() if k[:4] != 'TMX_'}, 'TMX_PROGRAM': str(program)}); return r.returncode, r.stdout
def test(t):
    global checks, failed; checks = failed = 0
    def said(want, game, *a, program=0, code=0): c, o = run(t, game, *a, program=program); right(c == code and o == want, f'{game} {a} program {program}: exit {c}, said was {o!r}, expected {want!r}')
    # the folder of the program that runs: in the update, or on the disc if there is none; and for the second program its own
    said('/app_home/data/x.dat -> game/update/USRDIR/data/x.dat\n/dev_hdd0/game/ABCD12345/PARAM.SFO -> game/update/PARAM.SFO\n/dev_bdvd/a -> game/disc/a\n', 'update', 'paths', '/app_home/data/x.dat', '/dev_hdd0/game/ABCD12345/PARAM.SFO', '/dev_bdvd/a')
    said('/app_home/data/x.dat -> game/disc/PS3_GAME/USRDIR/data/x.dat\n/app_home/../app_home//y -> game/disc/PS3_GAME/USRDIR/y\n/app_homes/x -> no such place\n/dev_hdd0/game/ABCD12345/x -> user/dev_hdd0/game/ABCD12345/x\n', 'without', 'paths', '/app_home/data/x.dat', '/app_home/../app_home//y', '/app_homes/x', '/dev_hdd0/game/ABCD12345/x')
    said('/app_home/x -> game/disc/PS3_GAME/USRDIR/x\n', 'two', 'paths', '/app_home/x'); said('/app_home/x -> game/disc/PS3_GAME/USRDIR/deep/x\n', 'two', 'paths', '/app_home/x', program=1)
    # what a game hears about itself
    said('boot 0 kind 1 attribute 1\npatch 0\nid 0 UPDA00001\nnumber 0 5\n', 'update', 'sfo'); said('boot 0 kind 1 attribute 0\nlog: cellGamePatchCheck: the game has no update\npatch FFFFFFFF8002CB27\nid 0 DISC00001\nnumber 0 5\n', 'without', 'sfo')
    (t / 'update/game/update/PARAM.SFO').rename(t / 'keep'); said('STOPPED: game/update/PARAM.SFO is missing\n', 'update', 'sfo', code=3); (t / 'keep').rename(t / 'update/game/update/PARAM.SFO')      # an update that game.txt names has to be there
    # the line at the start of the log
    none = 'code_ready start window_start file view damage network_started language code_hook rate_changed waits_for_job job_left_behind display_set marked asked reported flip reader_leaves card_start card_stop vertex_program scaled_copy flat settings_before standard option hands first_port where scheme in_match players triggers happens in_play paused place clock spu_place'; N = len(none.split())      # one more function: only this list
    said(f'the game brings: no hooks, no patches, 5 functions taken over, 0 of 0 native SPU loops, 0 pipelines, 0 of {N} functions of game.h, without: {none}\n', 'without', 'brings'); said(f'the game brings: 2 hooks, 1 patches, 5 functions taken over, 0 of 0 native SPU loops, 7 pipelines, {N} of {N} functions of game.h\n', 'without', 'brings', 'all', program=1)
    said(f'the game brings: no hooks, no patches, 5 functions taken over, 0 of 1 native SPU loops, 7 pipelines, {N - 1} of {N} functions of game.h, without: flip\n', 'update', 'brings', 'flip'); said(f'the game brings: no hooks, no patches, 5 functions taken over, 0 of 1 native SPU loops, 7 pipelines, {N - 1} of {N} functions of game.h, without: in_match\n', 'update', 'brings', 'in_match')
    # the numbers of the imports of a library
    said('room for all\n', 'without', 'imports', 1048, 1000); said('room for all\n', 'without', 'imports', 1, 2047); text = lambda n, f: f'STOPPED: libboat has {n} imports, numbered from {f} on: there is room for the numbers 1000 to 2047. Another imports_from in game.txt\n'; said(text(2, 2047), 'without', 'imports', 2, 2047, code=3); said(text(1049, 1000), 'without', 'imports', 1049, 1000, code=3); said(text(1, 999), 'without', 'imports', 1, 999, code=3)
    # shaders lie in every program of the game
    said('program of 16 bytes, begins with 11\nprogram of 16 bytes, begins with 22\n', 'two', 'programs'); (t / 'two/exe/game/sea.elf').rename(t / 'keep'); said('program of 16 bytes, begins with 11\ntrouble exe/game/sea.elf: cannot be opened\n', 'two', 'programs'); (t / 'keep').rename(t / 'two/exe/game/sea.elf')
    # extras: off leaves everything where it is; on has saved games of its own, copied once; what is only called alike stays; the normal ones are never touched
    u = t / 'without/user'; S = '/dev_hdd0/home/00000001/savedata'; keep = {u / 'dev_hdd0/home/00000001/savedata/A/S.SAV': b'mine', u / 'dev_hdd0/q/quick.sav': b'quick'}
    for f, x in keep.items(): f.parent.mkdir(parents=True, exist_ok=True); f.write_bytes(x)
    ask = ('extras', '/dev_hdd0/q/quick.sav,/dev_hdd1/P.SAV', S, S + '/A/S.SAV', S + 's/A', '/dev_hdd0/q/quick.sav', '/dev_hdd0/q/quick.sav2', '/dev_hdd1/P.SAV'); where_ = lambda *moved: ''.join(f"{x} -> user{'/extras' if i in moved else ''}{x}\n" for i, x in enumerate(ask[2:]))
    for ini in (None, '[extras]\non = 0\ninvincible = 1\n', '[picture]\non = 1\n[extras]\nlevels = 1\n[sound]\non = 1\n'):
        if ini: (u / 'settings.ini').write_text(ini)
        said('extras 0, invincible 0\nthen 0\n' + where_(), 'without', *ask); right(not (u / 'extras').exists(), f'extras are off and have a folder ({ini!r})')
    (u / 'settings.ini').write_text('[picture]\non = 0\n[extras]\nlevels = 0\non = 1\n'); on = 'log: extras: ON in this start (nothing chosen). A saved game of its own, no trophies or achievements\nextras 1, invincible 0\nlog: extras: invincible on\nthen 1\n' + where_(0, 1, 3, 5)
    said(on, 'without', *ask); copy = u / 'extras/dev_hdd0/home/00000001/savedata/A/S.SAV'; right(copy.exists() and copy.read_bytes() == b'mine' and (u / 'extras/dev_hdd0/q/quick.sav').exists() and (u / 'extras/dev_hdd0/q/quick.sav').read_bytes() == b'quick', 'the first start with extras has no copy of the saved games')
    if copy.exists(): copy.write_bytes(b'played with extras')
    said(on, 'without', *ask); right(copy.exists() and copy.read_bytes() == b'played with extras', 'the second start with extras copied again'); right(all(f.read_bytes() == x for f, x in keep.items()), 'extras changed a normal saved game')
    (u / 'settings.ini').write_text('[extras]\non = 0\n'); said('extras 0, invincible 0\nthen 0\n' + where_(), 'without', *ask); __import__('shutil').rmtree(u)
    # one program starts the other, twenty times, and the small process in front of them knows how it ended; a game of one program plays in the first process
    go = 'log: the game goes on with its program %s, %d bytes are handed over\nEND: the game goes on with another program\n'; name = [m.group(1) for m in re.finditer(r'(?m)^\[program (\w+)\]', (t / 'two/game.txt').read_text('utf8'))]
    said('begins\n' + ''.join(f'program {k % 2}, round {k + 1}, {k} bytes\n' + (go % (name[(k + 1) % 2], k + 1) if k < 20 else '') for k in range(21)) + 'ended with 5\n', 'two', 'handover', 20, code=5); right(not list((t / 'two/box/deeper').iterdir()), 'the block is left on the disk'); said('begins\nprogram 0, round -, 0 bytes\n', 'one', 'handover', 0, code=5)
    said('begins\nprogram 0, round 1, 0 bytes\nSTOPPED: the game wants to start /dev_bdvd/x.self, which is none of its programs in game.txt\nended with 3\n', 'two', 'handover', 1, '/dev_bdvd/x.self', code=3)
    o = subprocess.run([str(t / 'two/small.exe'), 'handover', '2', 'extras'], cwd=t / 'two', capture_output=True, text=True, env={k: v for k, v in os.environ.items() if k[:4] != 'TMX_'}); right(re.findall(r'extras (\S+)', o.stdout) == ['-', '6', '6'], f'what the first program decided about the extras is not told to the next ones: {o.stdout!r}')
    for number, much in (('1', {}), ('2', {'TMX_PROGRAM': name[1]})):      # started by somebody who has given on the words of a small process that is not its parent (a setup, a browser): it begins as everybody does
        o = subprocess.run([str(t / 'two/small.exe'), 'handover', '3'], cwd=t / 'two', capture_output=True, text=True, env={k: v for k, v in os.environ.items() if k[:4] != 'TMX_'} | {'TMX_HANDOVER': (t / 'two/handover-99/box/handover-4.bin').as_posix(), 'TMX_ROUND': number, 'TMX_STARTED': '1', 'TMX_CURTAIN': '4,8,0,0'} | much)
        right(o.returncode == 5 and [int(x) for x in re.findall(r'program (\d), round', o.stdout)] == [0, 1, 0, 1], f'with the words of a stranger (round {number}): exit {o.returncode}, said was {o.stdout!r}')
    p = subprocess.Popen([str(t / 'two/small.exe'), 'handover', '1', 'wait'], cwd=t / 'two', stdout=subprocess.PIPE, text=True, env={k: v for k, v in os.environ.items() if k[:4] != 'TMX_'}); who = next((int(l.split()[1]) for l in p.stdout if l.startswith('process ')), 0); p.kill(); p.wait()      # who ends the first process ends the game
    k = ctypes.windll.kernel32; k.OpenProcess.restype = ctypes.c_void_p; h = k.OpenProcess(0x100001, False, who); gone = not h or k.WaitForSingleObject(ctypes.c_void_p(h), 3000) == 0; right(gone, 'the game goes on although its first process was ended'); gone or k.TerminateProcess(ctypes.c_void_p(h), 1)
MISTAKES = [('handover', 'SetEnvironmentVariableA("TMX_EXTRAS_NOW", *x ? x : nullptr);', ''), ('tricks', 'if (!is_on("TMX_EXTRAS_NOW")) return; whole = true;', 'whole = true;'), ('tricks', "mine = !_strnicmp(l, \"[extras]\", 8);", 'mine = true;'), ('tricks', 'if (fs::exists(to, e) || !fs::exists(from, e)) return true;', 'if (!fs::exists(from, e)) return true; fs::remove_all(to, e);'), ('tricks', "&& (s.size() == sizeof kSaves - 1 || s[sizeof kSaves - 1] == '/')", ''), ('tricks', 'for (auto& f : files()) if (s == f) return true;', ''), ('tricks', 'for (auto& f : files()) bring(f);', ''), ('tricks', 'return on() && all[w]', 'return all[w]'), ('files', 'tricks::moved(s) ? paths.user + "/extras" : ', ''), ('handover', 'block.resize(h[2]);', 'block.resize(h[2]); h[2] -= h[2] > 9;'), ('handover', 'JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | ', ''), ('handover', 'finish(HANDED_OVER, "the', 'finish(0, "the'), ('handover', 'const u32 h[3] = { MARK, n, size };', 'const u32 h[3] = { MARK, 0, size };'), ('handover', 'if (game_file().programs.size() < 2 || watched()) return -1;', 'if (game_file().programs.size() < 2 || child()) return -1;'), ('handover', 'i.parent == by', 'true'),
    ('files', 'out = app_home() + out.substr(9)', 'out = game_folder() + "/USRDIR" + out.substr(9)'), ('files', 'const std::string& s = program_now().start;', 'const std::string& s = game_file().programs[0].start;'), ('files', 'if (game_file().has_update && starts(', 'if (starts('), ('services', '(update() ? paths.update : paths.disc + "/PS3_GAME")', 'paths.update'), ('services', 'st32(m + A(1), update());', 'st32(m + A(1), 1);'),
    ('services', 'if (!update()) { log(', 'if (false) { log('), ('modules', '(u64)v.back().base + v.back().import_count > kImportNumbers', '(u64)v.back().base + v.back().import_count > kImportNumbers + 1'), ('modules', 'v.back().base < kFirstLibraryImport || ', ''), ('programs', 'for (size_t k = 0; k < own.size(); k++) if', 'for (size_t k = 0; k < 1; k++) if'), ('brings', 'ENTRY(flip), ', 'ENTRY(display_set), '), ('brings', 'filled += name != nullptr;', 'filled++;'), ('brings', 'kGameLists[program_running]', 'kGameLists[0]')]
if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='tmx_small_') as t:
        t = Path(t); games(t)
        for f in FILES:
            if f != 'brings': cc(K / f'runtime/src/{f}.cpp', t / f'{f}.obj')
        build(t, True); test(t); print(f'{checks} checks, {failed} wrong' if failed else f'all right: {checks} checks'); bad = failed != 0
        if '--mutate' in sys.argv and not bad:
            missed = 0; quiet = True; (t / 'm').mkdir()
            for f, a, b in MISTAKES:
                s = (K / f'runtime/src/{f}.cpp').read_text('utf8')
                if s.count(a) != 1: missed += 1; print(f'NOT PLANTED {f}: the text is there {s.count(a)} times: {a[:80]}'); continue
                (t / f'm/{f}.cpp').write_text(s.replace(a, b), 'utf8'); build(t, False, [t / f'm/{f}.cpp']); test(t); missed += not failed; print('noticed    ' if failed else 'NOT NOTICED', f, a[:80])
            print(f'{len(MISTAKES) - missed} of {len(MISTAKES)} mistakes noticed'); bad = missed != 0
    sys.exit(bad)
