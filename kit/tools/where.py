"""Where the tools and the folders are: the only file of the kit that knows places of a PC. Every script asks here.

  KIT                 this kit
  GAME                the folder of the game: PORT_GAME, else the folder in which the script was started. It holds the game's lists and sources (src, tests, launcher)
                      and the player's data (exe, generated, build), which never leaves the PC
  enter()             goes into GAME, where the relative names exe/, generated/ and build/ hold, brings build/made up to date with game.txt, and returns the way from there to the kit (without spaces, for command lines)
  sources()           the runtime's sources: those of the kit and those of the game as if they lay in one folder
  CLANG_CL ...        a compiler: PORT_LLVM, then tools/llvm in the kit or the game (as in a release), then Visual Studio 2022 with its clang
  SHADER_TOOLS        glslang, spirv-val, libshaderc and the validation layers: PORT_SHADER_TOOLS, then tools/shader, then MSYS2. Also handed on to the tests' programs under the name PORT_SHADER_TOOLS
On the command line it prints one place, for the shell scripts: python tools/where.py clang-cl|lld-link|llvm-lib|ninja|vcvars|shader-tools|llvm-release|wsl|kit|game"""
import os, shutil, sys
from pathlib import Path
sys.path.append(str(Path(__file__).resolve().parent))                 # for game_file
KIT = Path(__file__).resolve().parents[1]
GAME = Path(os.environ.get('PORT_GAME') or os.getcwd()).resolve()
WSL = os.environ.get('PORT_WSL', 'Ubuntu-24.04')                        # the Linux whose LLVM reads PowerPC, for tests of the translator only

def need_game():
    if GAME == KIT or KIT in GAME.parents: sys.exit('which game? Start this in the folder of the game, or name it in PORT_GAME')
    return GAME
def enter():
    os.environ['PORT_GAME'] = str(need_game()); os.chdir(GAME)
    try: way = os.path.relpath(KIT, GAME)
    except ValueError: way = str(KIT)                                   # another drive
    if ' ' in way: sys.exit(f'the way from the game to the kit must not contain a space: {way}')
    if (GAME / 'game.txt').exists(): import game_file; game_file.make(GAME)      # build/made: what the compiler needs of it, always as game.txt is now
    return Path(way)

def first(name, places, what):
    for p in places:
        if p and (Path(p) / name).exists(): return Path(p)
    return Missing(what)
class Missing:                                                          # only somebody who needs the tool is told that it is not there
    def __init__(s, what): s.what = what
    def __truediv__(s, name): return Missing(s.what)
    def __fspath__(s): sys.exit(f'{s.what} was not found: see tools/where.py')
    __str__ = __fspath__
_vs = [Path(os.environ.get(v) or d) / 'Microsoft Visual Studio/2022' / e for e in ('BuildTools', 'Community', 'Professional', 'Enterprise') for v, d in (('ProgramFiles(x86)', 'C:/Program Files (x86)'), ('ProgramFiles', 'C:/Program Files'))]
LLVM = first('clang-cl.exe', [os.environ.get('PORT_LLVM'), KIT / 'tools/llvm/bin', GAME / 'tools/llvm/bin'] + [v / 'VC/Tools/Llvm/x64/bin' for v in _vs], 'a compiler (clang-cl)')
CLANG_CL = LLVM / 'clang-cl.exe'; LLD_LINK = LLVM / 'lld-link.exe'; LLVM_LIB = LLVM / 'llvm-lib.exe'
VCVARS = first('vcvars64.bat', [v / 'VC/Auxiliary/Build' for v in _vs], 'Visual Studio 2022 (vcvars64.bat)') / 'vcvars64.bat'
NINJA = first('ninja.exe', [KIT / 'tools/ninja'] + [v / 'Common7/IDE/CommonExtensions/Microsoft/CMake/Ninja' for v in _vs], 'ninja') / 'ninja.exe'
LLVM_RELEASE = Path(os.environ.get('PORT_LLVM_RELEASE', 'C:/Program Files/LLVM'))       # LLVM's own release for Windows, version 20: the compiler that is packed with a port
SHADER_TOOLS = first('libshaderc_shared.dll', [os.environ.get('PORT_SHADER_TOOLS'), KIT / 'tools/shader', 'C:/msys64/ucrt64/bin'], 'the shader compiler (libshaderc)')
if isinstance(SHADER_TOOLS, Path): os.environ['PORT_SHADER_TOOLS'] = SHADER_TOOLS.as_posix()

class Both:
    """Folders as if they were one; what stands further in front hides what comes later."""
    def __init__(s, *folders): s.folders = [Path(f) for f in folders]
    def __truediv__(s, name): return next((f / name for f in s.folders if (f / name).exists()), s.folders[-1] / name)
    def glob(s, pattern): return sorted({p.relative_to(f).as_posix(): p for f in reversed(s.folders) for p in f.glob(pattern)}.values(), key=lambda p: p.name)
    def copy(s, to, pattern='*'):                                       # the files themselves, not the folders in them, into one folder; for tests that plant a mistake
        Path(to).mkdir(parents=True, exist_ok=True); [shutil.copy2(p, to) for p in s.glob(pattern) if p.is_file()]
    @property
    def includes(s): return [f'-I{f.as_posix()}' for f in s.folders]
def sources(way=KIT, game='src'): return Both(*filter(None, [os.environ.get('TMX_SRC')]), game, Path(way) / 'runtime/src')      # TMX_SRC: a folder with changed files, looked at first

if __name__ == '__main__':
    a = {'clang-cl': CLANG_CL, 'lld-link': LLD_LINK, 'llvm-lib': LLVM_LIB, 'ninja': NINJA, 'vcvars': VCVARS, 'shader-tools': SHADER_TOOLS, 'wsl': WSL, 'llvm-release': LLVM_RELEASE, 'kit': KIT, 'game': GAME}
    if len(sys.argv) != 2 or sys.argv[1] not in a: sys.exit(__doc__)
    x = a[sys.argv[1]]; print(x if isinstance(x, str) else Path(os.fspath(x)).as_posix())
