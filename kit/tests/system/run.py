"""Stress test of the system layer: python ../kit/tests/system/run.py [TEST ...]; --mutate plants mistakes and expects the test to notice them (needs a built runtime).
TMX_SRC, TMX_TESTS, TMX_TEST_OUT: other folders for the runtime's source, the tests and the output."""
import os, re, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools')); import game_file, where; K = where.enter(); SRC = where.sources(K); TEST = where.Both(os.environ.get('TMX_TESTS', 'tests/system'), K / 'tests/system');      # the kit's tests and the game's
O = Path(os.environ.get('TMX_TEST_OUT', 'build/tests/system')); O.mkdir(parents=True, exist_ok=True); isinstance(where.SHADER_TOOLS, Path) and os.environ.setdefault('TMX_SHADERC', str(where.SHADER_TOOLS / 'libshaderc_shared.dll')); os.environ.update({k: '0' for k in ('SDL_JOYSTICK_HIDAPI', 'SDL_XINPUT_ENABLED', 'SDL_JOYSTICK_RAWINPUT', 'SDL_JOYSTICK_DIRECTINPUT', 'SDL_JOYSTICK_WGI', 'SDL_JOYSTICK_GAMEINPUT')}); os.environ['TMX_NULL_GPU'] = '1'   # nothing is drawn here: tests/gpu does that
SDL = os.environ.get('TMX_SDL', f'{K.as_posix()}/launcher/third_party/sdl3')
CL = where.CLANG_CL
EXE = game_file.of().game.program + '.exe'                            # called like the game (program in game.txt). It was system.exe for every game, like a part of Windows, and Microsoft Defender took it for malware and deleted it
FLAGS = '-nologo -std:c++20 -O2 -EHsc -arch:AVX2 -clang:-frounding-math -D_CRT_SECURE_NO_WARNINGS -Wno-unused-lambda-capture -Wno-c++11-narrowing -Wno-deprecated-volatile -Wno-unused-value'.split() + [f'-I{SDL}/include', f'-I{K}/runtime/include', f'-I{K}/third_party', f'-I{K}/third_party/fsr3/made', '-Ibuild/made', '-I.']
OUT = (TEST / 'left_out.txt').read_text().split() if (TEST / 'left_out.txt').exists() else []      # sources of the game that the tests stand in for
PARTS = [p.stem for p in SRC.glob('*.cpp') if p.stem not in ('main', 'modules', 'menu_book', 'menu_movie', 'menu_calibration', 'upscale_menu', *OUT)]; TESTS = [p.stem for p in sorted(TEST.glob('*.cpp'), key=lambda p: p.stem != 'system')]   # system first: its tests register first
def cc(src, obj): r = subprocess.run([CL, *FLAGS, *SRC.includes, *TEST.includes, '-c', str(src), f'-Fo{obj}'], capture_output=True, text=True); return r.returncode, r.stdout + r.stderr
def link(objs, exe): r = subprocess.run([CL, '-nologo', *map(str, objs), f'-Fe{exe}', '-link', '-STACK:16777216', 'user32.lib', 'gdi32.lib', 'shell32.lib', f'{SDL}/SDL3-static.lib', 'winmm.lib', 'imm32.lib', 'setupapi.lib', 'version.lib', 'ole32.lib', 'oleaut32.lib', 'advapi32.lib', 'cfgmgr32.lib'], capture_output=True, text=True); return r.returncode, r.stdout + r.stderr
def build():
    jobs = [(TEST / f'{t}.cpp', O / f't_{t}.obj') for t in TESTS] + [(SRC / f'{p}.cpp', O / f'{p}.obj') for p in PARTS] + [(Path('build/made/game_text.cpp'), O / 'game_text.obj')]
    seen = max(f.stat().st_mtime for d in (K / 'runtime', K / 'third_party', K / 'tests/system', K / 'launcher/third_party/sdl3/include', Path('src'), Path('tests/system'), Path('build/made')) if d.exists() for f in d.rglob('*') if f.suffix in ('.h', '.inc', '.hpp', '.inl')); seen = max(seen, Path(__file__).stat().st_mtime)
    jobs_new = [(s, o) for s, o in jobs if not o.exists() or o.stat().st_mtime <= max(seen, Path(s).stat().st_mtime)]      # what is newer than its source and than every header stays
    with ThreadPoolExecutor(int(os.environ.get('TMX_JOBS') or 8)) as ex: done = dict(zip([o for _, o in jobs_new], ex.map(lambda j: cc(*j), jobs_new)))
    for o, (code, _) in done.items():
        if code: o.unlink(missing_ok=True)
    res = [done.get(o, (0, '')) for _, o in jobs]
    for (s, _), (code, out) in zip(jobs, res):
        if code: sys.exit(f'{s}\n{out[:3000]}')
    code, out = link([o for _, o in jobs], O / EXE)
    if code: sys.exit(out[:3000])
MUTANTS = [  # file, original, mistake, tests that should notice
    ('sync', 'if (!--x->count) mutex_pass_on(x); return OK;', 'if (!--x->count) { x->owner = nullptr; x->pop(); } return OK;', 'mutex'),
    ('sync', 'w.mode = 1; o->push(w); mutex_pass_on(x); t.on = A(0);', 'w.mode = 1; mutex_pass_on(x); x->close(); SwitchToThread(); x->open(); o->push(w); t.on = A(0);', 'turns'),
    ('sync', 'if (x->owner) x->push(*w); else {', 'if (x->owner) { x->push(*w); x->remove(*w); } else {', 'ring'),
    ('sync', 'x->count = (u32)w->data[0]; x->wake(w); }', 'x->count = 1; x->wake(w); }', 'mutex'),
    ('sync', 'late = true; o->remove(w); cond_pass_on(x, &w); if (w.done) break; }', 'late = true; o->remove(w); break; }', 'ring'),
    ('sync', 'if (lw_leave_free(l, id)) return;', 'if (l->waiting || true) { InterlockedExchange((volatile LONG*)&l->owner, (LONG)FREE); return; }', 'light'),
    ('sync', 'add_waiting(l, 1); LONG seen = lw_try(l, t);', 'LONG seen = lw_try(l, t); for (int i = 0; i < 50; i++) _mm_pause(); add_waiting(l, 1);', 'lightmeet'),
    ('sync', '(LONG)(w && !again ? be(w->thread->id) : (u32)FREE)', '(LONG)(u32)FREE', 'light'),
    ('sync', 'o->push(w); l->depth = 0; if (!lw_leave_free(l, t.id)) lw_pass_on(l, q);', 'l->depth = 0; if (!lw_leave_free(l, t.id)) lw_pass_on(l, q); q->close(); SwitchToThread(); q->open(); o->push(w);', 'lightturns'),
    ('sync', 'add_waiting(l, 1); if (lw_try(l, *w->thread) == (LONG)FREE)', 'if (lw_try(l, *w->thread) == (LONG)FREE && (add_waiting(l, 1), true))', 'lightring'),
    ('sync', '(*p)->thread->priority > w.thread->priority', '(*p)->thread->priority < w.thread->priority', 'order'),
    ('sync', 's->wake(w); else s->value++;', 's->wake(w), s->value++; else s->value++;', 'semaphore'),
    ('sync', 'bool w = x->first->mode; if (w && x->readers) break;', 'bool w = x->first->mode;', 'rwlock'),
    ('sync', 'if (r) rwlock_next(x); return r;', 'return r;', 'rwlock'),
    ('sync', 'if (q->events.size() >= q->size) return EBUSY_; ', '', 'events'),
    ('sync', 't.due += t.period; if (t.due <= now) t.due = now + t.period;', 't.due = now + t.period + 300;', 'timers'),
    ('threads', '(LONG)(ok ? v + 2 : v)', '(LONG)v', 'reservations'),
    ('threads', 'bool held = c.res_size == size && c.res_addr == ea;', 'bool held = true;', 'reservations'),
    ('threads', 'stack_memory.give(t.stack); library_memory.give(t.tls);', 'stack_memory.give(t.stack);', 'threads'),
    ('threads', 'while (ld32(m + once) == 1) SleepConditionVariableSRW(&done, &lock, INFINITE, 0);', '', 'threads'),
    ('core', 'if (at + size <= a) break;', 'if (at + size <= a + 16) break;', 'memory'),
    ('core', 'if (page < 0x1000) memset(g + at, 0, size);', '', 'memory'),
    ('core', 'o.saved.assign(g + o.last, g + o.last + o.size); ', '', 'memory'),
    ('files', 'make_parents(w); if (!have && there && !cut &&', 'make_parents(w); if (false &&', 'files'),
    ('files', 'if (v.empty()) return false; v.pop_back(); continue;', 'v.push_back(p); continue;', 'files'),
    ('files', 'f->at += n; ReleaseSRWLockExclusive', 'ReleaseSRWLockExclusive', 'files'),
    ('services', '(mo > 2 ? -3 : 9)', '(mo > 3 ? -3 : 9)', 'clock'),
    ('gcm', 'if (get - from >= segment) break;', 'break;', 'queue'),
    ('gcm', 'if (flip_mode == 2 && rate_now() == 30) { u64 since', 'if (flip_mode == 1 && rate_now() == 30) { u64 since', 'queue'), ('gcm', 'st32(g + labels + 0x10 + i, 0);', ';', 'queue'), ('gcm', 'wait_a_little(rounds++, at, ready);', 'wait_a_little(0, at, ready);', 'queue'), ('gcm', '& 7) ^ 7) * 0x40);', '& 7)) * 0x40);', 'queue'),
    ('services', 'if (creating) write_sfo(content);', '', 'gamedata'), ('services', '{ 102, "PARENTAL_LEVEL" }', '{ 101, "PARENTAL_LEVEL" }', 'gamedata'),
    ('files', 'cut && write ? CREATE_ALWAYS', 'cut && write && create ? CREATE_ALWAYS', 'files'),
    ('event_flags', 'if (mode & CLEAR) f->bits &= ~want;', 'if (mode & CLEAR) f->bits = 0;', 'flags'), ('event_flags', '== ALL ? (f->bits & want) != want', '== ALL ? !(f->bits & want)', 'flags'), ('event_flags', 'if (f->single && f->first) return EPERM_;', '', 'flags'),
    ('spu_threads', 'if (!same_line(g + ea, t.kept)) { InterlockedExchange(line, (LONG)v); return false; }', '', 'spulines'),
    ('spu_threads', '_mm_blendv_epi8(now, x, keep)', 'now', 'spulines'),
    ('spu_threads', 'if (InterlockedCompareExchange(line, (LONG)(v | 1), (LONG)v) != (LONG)v) return false;', 'v = line_read(ea); InterlockedExchange(line, (LONG)(v | 1));', 'spulines'),
    ('spu_threads', 'if (!t.reserved || t.line != ea) return false;', '', 'spulines'),
    ('spu_threads', 'copy_line(g + ea, from); InterlockedExchange(line, (LONG)(v + 2));', 'copy_line(g + ea, from); InterlockedExchange(line, (LONG)v);', 'spulines'),
    ('spu_threads', 'l + 128 > ea && l < ea + size) poke(*t);', 'l + 128 > ea && l > ea + size) poke(*t);', 'shortwaits'),
    ('spu_threads', 'if (line && t.reserved) us = 1000;', 'if (line && t.reserved) us = 0;', 'spuplain'),
    ('spu_threads', '(k.lsa & ~15u) | (ea & 15), k.eah', 'k.lsa & ~15u, k.eah', 'spumoves'), ('spu_threads', '(n + 15 & ~15u)', 'n', 'spumoves'), ('spu_threads', 't.behind[tag].push_front(k);', '{}', 'spumoves'),
    ('spu_threads', 'if (t.mfc.stalled >> tag & 1 && op & 7) {', 'if (false) {', 'spumoves'), ('spu_threads', 't.mfc.stalled |= 1u << tag; t.stall_news', 't.stall_news', 'spumoves'), ('spu_threads', '!t.mfc.tag_mask || t.mfc.tag_mask != open : true', '!open : true', 'spumoves'),
    ('spu_threads', 't.sig_or >> k & 1 && t.sig_full[k] ? t.sig[k] | x : x', 'x', 'spuevents'), ('spu_threads', 'if (code < 64 || code == 128) {', 'if (code < 128) {', 'spuevents'), ('spu_threads', 'if (t.dec_armed && (s32)decrementer(t) < 0)', 'if (false)', 'spuevents'),
    ('spu_threads', 'o.t[i]->dying = true; poke(*o.t[i]);', 'o.t[i]->dying = true;', 'spugroups'), ('spu_threads', 'memset(t.ls, 0, LS);', '', 'spugroups'), ('spu_threads', 'if (!o.cause) { o.cause = 1; o.status = t.out; }', '', 'spugroups'),
    ('gcm', 'for (u32 i = 0; rd(a) != x; i++) { if (i == 1)', 'for (u32 i = 0; i < 100 && rd(a) != x; i++) { if (i == 1)', 'queue'),
]
for extra in TEST.glob('*.mutants.py'): MUTANTS += eval(extra.read_text(encoding='utf8'))   # one list of the same form per part
def mutant_header(k):                                                  # a mistake in a header: everything that includes it is compiled again with it
    f, a, b, test = MUTANTS[k]; s = (SRC / f).read_text(encoding='utf8')
    if s.count(a) != 1: return k, f'text found {s.count(a)} times', False
    d = O / f'm{k}'; d.mkdir(exist_ok=True); (d / f).write_text(s.replace(a, b), encoding='utf8'); swap = {}
    for x, n in [(SRC / f'{p}.cpp', p) for p in PARTS] + [(TEST / f'{t}.cpp', f't_{t}') for t in TESTS]:
        t = x.read_text(encoding='utf8', errors='replace')
        if f'#include "{f}"' not in t: continue
        (d / f'{n}.cpp').write_text(t, encoding='utf8'); code, out = cc(d / f'{n}.cpp', d / f'{n}.obj'); swap[n] = d / f'{n}.obj'
        if code: return k, 'does not compile: ' + out[:300], False
    code, out = link([swap.get(n, O / f'{n}.obj') for n in [f't_{t}' for t in TESTS] + PARTS] + [O / 'game_text.obj'], d / EXE)
    if code: return k, 'does not link', False
    try: r = subprocess.run([str((d / EXE).resolve()), test], capture_output=True, text=True, timeout=12); return k, f'exit {r.returncode}', r.returncode != 0
    except subprocess.TimeoutExpired: return k, 'stands still', True
def mutant(k):
    if MUTANTS[k][0].endswith('.h'): return mutant_header(k)
    f, a, b, test = MUTANTS[k]; s = (SRC / f'{f}.cpp').read_text(encoding='utf8')
    if s.count(a) != 1: return k, f'text found {s.count(a)} times', False
    d = O / f'm{k}'; d.mkdir(exist_ok=True); src = d / f'{f}.cpp'; src.write_text(s.replace(a, b), encoding='utf8'); code, out = cc(src, d / f'{f}.obj')
    if code: return k, 'does not compile: ' + out[:300], False
    code, out = link([*(O / f't_{t}.obj' for t in TESTS), *(d / f'{p}.obj' if p == f else O / f'{p}.obj' for p in PARTS), O / 'game_text.obj'], d / EXE)
    if code: return k, 'does not link', False
    try: r = subprocess.run([str((d / EXE).resolve()), test], capture_output=True, text=True, timeout=30, cwd=d if False else '.'); return k, f'exit {r.returncode}', r.returncode != 0
    except subprocess.TimeoutExpired: return k, 'stands still', True
if __name__ == '__main__':
    build()
    if '--mutate' in sys.argv:                                        # further names: only mistakes in these source files
        only = [a for a in sys.argv[1:] if a != '--mutate']
        with ThreadPoolExecutor(int(os.environ.get('TMX_JOBS', '6'))) as ex: res = list(ex.map(mutant, [k for k in range(len(MUTANTS)) if not only or MUTANTS[k][0] in only]))
        for k, why, ok in res:
            if not ok: print('NOT NOTICED', k, MUTANTS[k][0], MUTANTS[k][1][:70], '|', why)
        print(sum(ok for *_, ok in res), 'of', len(res), 'mistakes noticed')
    else:
        # until 26 December 2026 one test that ended the program hid all those behind it (in a game without files 131 of 151), and nobody saw it. Now it is named, and the others go on
        exe = str(O / EXE); todo = sys.argv[1:] or subprocess.run([exe, '--list'], capture_output=True, text=True).stdout.split(); need = set((TEST / 'needs_a_game.txt').read_text('utf8').split()) if not sys.argv[1:] and re.search(r'(?m)^title_id = ABCD12345', Path('game.txt').read_text('utf8')) and (TEST / 'needs_a_game.txt').exists() else set(); assert need <= set(todo), 'needs_a_game.txt names a test that is not there'; todo = [n for n in todo if n not in need]; every = len(todo); done = {}; assert every, 'the program names no tests'
        while todo:
            r = subprocess.run([exe, *todo], capture_output=True, text=True, errors='replace'); L = (r.stdout + r.stderr).splitlines(); now = {m[1]: m[2] for l in L if (m := re.match(r'(\S+) +(right|WRONG)  [\d.]+ s$', l))}; done |= now; left = [n for n in todo if n not in now]
            print('\n'.join(l for l in L if (left and l in L[-12:]) or not re.match(r' +\d+\.\d{6} ', l))[-6000:])
            if left: done[left[0]] = 'ENDED'; print(f'{left[0]:14s} ENDED THE PROGRAM, code {r.returncode & 0xFFFFFFFF:X}'); left = left[1:]
            todo = left
        good = sum(v == 'right' for v in done.values()); bad = [f'{k} ({v})' for k, v in done.items() if v != 'right']; print(f'{good} of {every} right' + (': not ' + ', '.join(bad) if bad else '') + (f'; {len(need)} not tried: they need films, trophies or files of a real game' if need else '')); sys.exit(bool(bad))
