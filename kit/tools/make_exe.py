"""Makes PROGRAM.exe in the folder of the game, for a port that was built on this PC: python ../kit/tools/make_exe.py        in the folder of the game; Windows only, about 5 seconds
A double click on it starts build/runtime/tmx.exe (tools/build_runtime.py) with the folder `user` for saves and settings and the log build/run/log.txt; a TMX_ variable that is already set stays, and arguments are passed on.
Name, title, version and icon come from game.txt; without the icon's file the program gets none. What [start] of game.txt sets is for the packed program only, here as with tmx.exe alone. A file of that name that this script did not make is left alone.
It only starts the game: after a new build it need not be made again, only after a change of those four in game.txt.
It is no release. The program for players, with the setup and without any code of the game, is made by launcher/build.py and tools/make_release.ps1. An icon out of your copy of the game stays on your PC, and so does this program then."""
import os, shutil, subprocess, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent)); import game_file, where
MARK = 'Made by tools/make_exe.py'.encode('utf-16le')                   # stands in the program (launcher/starter/start.rc)

def main():
    if len(sys.argv) > 1: sys.exit(__doc__)
    if os.name != 'nt': sys.exit('make_exe.py makes a program for Windows')
    P = where.need_game(); G = game_file.make(P); S = where.KIT / 'launcher/starter'; MADE = P / 'build/made'; O = P / 'build/starter'; O.mkdir(parents=True, exist_ok=True); name = f'{G.game.program}.exe'
    if (P / name).exists() and MARK not in (P / name).read_bytes(): sys.exit(f'{P / name} was not made by this script (is it the packed program?): it is left alone. Move it away first')
    icon = P / 'launcher' / G.game.icon; env = {k.upper(): v for k, v in os.environ.items()}; said = subprocess.run(f'"{where.VCVARS}" >nul && set', shell=True, capture_output=True, encoding='oem', errors='replace').stdout
    env.update((k.upper(), v) for k, v in (l.split('=', 1) for l in said.splitlines() if '=' in l) if k.upper() in ('PATH', 'INCLUDE', 'LIB', 'LIBPATH'))
    rc = shutil.which('rc.exe', path=env.get('PATH', '')) or sys.exit('rc.exe was not found: it belongs to the Windows SDK, which Visual Studio installs')
    def run(*a):
        try: wrong = subprocess.run([str(x) for x in a], env=env, cwd=O).returncode
        except OSError as e: sys.exit(f'{name} was not made: {e}. Is the way to the folder of the game very long?')
        if wrong: sys.exit(f'{name} was not made')
    run(rc, '/nologo', '/c65001', *(['/d', 'WITH_ICON'] if icon.exists() else []), '/i', MADE, '/i', P / 'launcher', '/i', where.KIT / 'launcher', '/fo', O / 'start.res', S / 'start.rc')
    run(where.CLANG_CL, '-nologo', '-std:c++20', '-O1', '-MT', '-W4', '-EHsc', '-DUNICODE', '-D_UNICODE', f'-I{MADE}', S / 'start.cpp', f'-Fo{O / "start.obj"}', f'-Fe{O / "start.exe"}', '-link', O / 'start.res', '-SUBSYSTEM:WINDOWS', 'user32.lib')
    try: os.replace(O / 'start.exe', P / name)                            # only a finished one takes the place of the old one
    except PermissionError: sys.exit(f'{name} could not be replaced: is it running, or open in another program?')
    print(f'made: {P / name}'); icon.exists() or print(f'without an icon: launcher/{G.game.icon} is not there')
    (P / 'build/runtime/tmx.exe').exists() or print('the game itself is not built yet: tools/build_runtime.py makes build/runtime/tmx.exe')
if __name__ == '__main__': main()
