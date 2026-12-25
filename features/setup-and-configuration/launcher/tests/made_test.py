"""Damage to what the setup made, and mistakes planted in prepare.cpp that the test has to notice. On the processor only.
  python launcher/tests/made_test.py WORK_FOLDER --built FOLDER --release FOLDER --data DATA --disc FOLDER --update FOLDER --decrypt FOLDER [--first] [--mutants]      --first: DATA was made without the update. DATA: what a setup made; only a copy of it is damaged. --built: OUT of build.py"""
import os, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
a = sys.argv[1:]; R = Path(__file__).resolve().parents[1]
def take(n): i = a.index(n); v = a[i + 1]; del a[i:i + 2]; return Path(v).resolve()
mutants = '--mutants' in a; first = ['first'] if '--first' in a else []; first and 'kPlaysWithoutUpdate = true;' not in (Path(__file__).parents[1] / 'src/sources.h').read_text('utf8') and sys.exit('--first: this port does not play without the update (sources.h)'); a = [x for x in a if x not in ('--mutants', '--first')]; built, release, data, disc, update, decrypt = (take('--' + n) for n in ('built', 'release', 'data', 'disc', 'update', 'decrypt')); W = Path(a[0]).resolve(); W.mkdir(parents=True, exist_ok=True)
def copy(to):
    shutil.rmtree(to, ignore_errors=True); to.mkdir()
    for n in ('exe', 'generated', 'tools'): shutil.copytree(data / n, to / n)
    (to / 'build/code/obj').mkdir(parents=True); shutil.copy2(data / 'tmx_code.dll', to); [shutil.copy2(data / 'build/code' / n, to / 'build/code') for n in ('made.txt', 'ready.txt')]; [os.link(p, to / 'build/code/obj' / p.name) for p in (data / 'build/code/obj').iterdir()]
def run(program, name): d = W / name; copy(d); r = subprocess.run([str(program), str(release), str(d), str(disc), str(update), str(decrypt), *first], capture_output=True); shutil.rmtree(d, ignore_errors=True); return r.returncode, (r.stdout + r.stderr).decode('utf8', 'replace').strip()
code, out = run(built / 'tests/made_test.exe', 'data'); print(out[-3000:])
if code or not mutants: sys.exit(code)
M = [('the start does not look below exe', 'for (auto& f : made_in_exe(t)) { h = mix', 'for (auto& f : std::vector<fs::path>{}) { h = mix'), ('what is left of the other version counts', 'std::erase_if(v, [&](auto& f)', 'if (false) std::erase_if(v, [&](auto& f)'), ('the time does not count', 'std::format("{} {}", n, when.time_since_epoch().count())', 'std::format("{} {}", n, 0)'), ('the size does not count', 'std::format("{} {}", n, when.time_since_epoch().count())', 'std::format("{} {}", 0, when.time_since_epoch().count())'),
     ('the files beside a result do not count', 'uint64_t h = of_place(4, p); for (auto& a : also)', 'uint64_t h = of_place(4, p); for (auto& a : Also{})'), ('a damaged decrypted file stays', 'if (is == x.sha) continue; auto k', 'if (true) continue; auto k'), ('the whole look forgets what was decrypted', 'std::vector<std::string> bad = not_decrypted(t); Book', 'std::vector<std::string> bad; Book'),
     ('the whole look forgets the steps', '.starts_with("exe/")) look(', '.starts_with("nowhere/")) look('), ('the whole look forgets the DLL', 'look("tmx_code.dll", t.data / "tmx_code.dll", {}); if (looked)', 'if (looked)'), ('it is found but not made again', 'if (!bad.empty()) fs::remove(t.data / "build/code/ready.txt", e);', ''), ('a changed result of a step is taken', 'return fs::exists(result, e) && v == line(h, of_result(result, also)); }', 'return fs::exists(result, e); }')]
if '--patches' in (R / 'code/prepare.txt').read_text('utf8'): M.append(('the last word of a command counts as its result', 't.data / result_name(r); }', 't.data / words(r.command).back(); }'))
src = (R / 'src/prepare.cpp').read_text('utf8'); CL = r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin\clang-cl.exe'; objects = [built / f'obj/ui_{n}.obj' for n in 'made_test sources packages options raster pointer native_setup menu_cursor imgui imgui_draw imgui_tables imgui_widgets'.split()]
flags = ['-nologo', '-std:c++20', '-O1', '-EHsc', '-MT', '-w', '-DUNICODE', '-D_UNICODE', '-DNOMINMAX', '-D_CRT_SECURE_NO_WARNINGS', '-DTMX_INPUT_LAYER=1', '-DTMX_OVERLAY=1', *(f'-I{R / x}' for x in ('.', 'shared', 'src', 'third_party/imgui'))]; libs = 'user32.lib gdi32.lib shell32.lib ole32.lib advapi32.lib dxgi.lib'.split()
def one(i):
    what, was, now = M[i]; assert src.count(was) == 1, (what, src.count(was)); d = W / f'm{i}'; shutil.rmtree(d, ignore_errors=True); d.mkdir(); (d / 'prepare.cpp').write_text(src.replace(was, now), 'utf8')
    for c in ([CL, *flags, '-c', str(d / 'prepare.cpp'), f"-Fo{d / 'prepare.obj'}"], [CL, '-nologo', *map(str, objects), str(d / 'prepare.obj'), f"-Fe{d / 'made_test.exe'}", '-link', '-subsystem:console', '-entry:wmainCRTStartup', *libs]):
        r = subprocess.run(c, capture_output=True, cwd=R)
        if r.returncode: return what, 'is not built: ' + (r.stdout + r.stderr).decode('utf8', 'replace')[-600:]
    code, out = run(d / 'made_test.exe', f'data{i}'); return what, None if code and 'FAILED' in out else 'was not noticed'
with ThreadPoolExecutor(4) as p: res = list(p.map(one, range(len(M))))
for w, r in res: print('noticed ' if not r else 'MISSED  ', w, r or '')
sys.exit(any(r for _, r in res))
