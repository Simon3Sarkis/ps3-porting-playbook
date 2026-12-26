"""Real pictures of folders for the guide, as Windows shows them, without a window that anybody sees:  python explorer_pictures.py GAME_FOLDER WORK_FOLDER [NAME ...]
Windows' own view of a folder (the one inside Explorer) runs in a program of ours (explorer_view.cpp) on a desktop of its own; Explorer's bars around it are not there. The files are made up. What is shown stands in GAME_FOLDER/pictures.py (FOLDERS)."""
import os, runpy, shutil, subprocess, sys, threading, time
from pathlib import Path
sys.path[:0] = [str(Path(__file__).resolve().parents[2] / 'tests'), str(Path(__file__).parent)]; import unseen as u
HERE = Path(__file__).resolve().parent; CL = r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin\clang-cl.exe'
def view(W):
    e = W / 'explorer_view.exe'; s = HERE / 'explorer_view.cpp'
    if not e.exists() or e.stat().st_mtime < s.stat().st_mtime: W.mkdir(parents=True, exist_ok=True); r = subprocess.run([CL, '-nologo', '-std:c++20', '-O1', '-EHsc', '-DUNICODE', '-D_UNICODE', '-D_CRT_SECURE_NO_WARNINGS', '-w', str(s), f'-Fo{W / "explorer_view.obj"}', f'-Fe{e}'], capture_output=True, text=True); r.returncode and sys.exit(r.stdout + r.stderr)
    return e
def take(G, W, name, p):
    d = p['folder']; d.exists() or p['fill'](d);
    if not (i := d / 'desktop.ini').exists(): i.write_text('[ViewState]\nMode=\nVid=\nFolderType=Generic\n'); subprocess.run(['attrib', '+h', '+s', str(i)]); subprocess.run(['attrib', '+r', str(d)])      # else Windows may take it for a folder of downloads and group it by date
    w, h = p['size']; out = W / f'{name}.txt'; out.unlink(missing_ok=True); line = f'"{os.environ["ComSpec"]}" /c ""{view(W)}" "{d}" {w} {h} {p.get("more", "")} > "{out}""'; i = u.start(line, W, dict(os.environ))
    try:
        for k in range(80):
            time.sleep(.25); s = out.read_text('utf8', 'replace') if out.exists() else ''
            if 'ready' in s or 'no ' in s: break
        time.sleep(1); v = [x for x in u.windows() if x[3] in ('GuidePicture', '#32768', '#32770', 'NativeHWNDHost') or 'Extract' in x[1]]; print(name, s.replace('\n', ' | ')[:900], [(x[1], x[2], x[3]) for x in v])
        base = next(x for x in v if x[3] == 'GuidePicture'); want = [x for x in v if x[0] != base[0]]
        if p.get('only'): x = want[0]; q = u.shot(x[0])
        else:
            L, T, R, B = base[2]; q = u.shot(base[0])
            for x in reversed(want): q.paste(u.shot(x[0]), (x[2][0] - L, x[2][1] - T))
        q = q.crop((11, 0, q.width - 11, q.height - 11)) if p.get('frame', True) else q; (G / 'pictures').mkdir(exist_ok=True); q.save(G / 'pictures' / f'{name}.png', optimize=True); print('   ', q.size); return True
    finally: subprocess.run(['taskkill', '/F', '/T', '/PID', str(i.pid)], capture_output=True)
if __name__ == '__main__':
    G, W = (Path(x).resolve() for x in sys.argv[1:3]); all_ = runpy.run_path(str(G / 'pictures.py'), init_globals=dict(W=W))['FOLDERS']; bad = 0
    for n, p in all_.items():
        if sys.argv[3:] and n not in sys.argv[3:]: continue
        bad += not take(G, W, n, p)
    sys.exit(bad)
