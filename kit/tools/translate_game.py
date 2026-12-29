"""From the decrypted programs to C++: python ../kit/tools/translate_game.py [STEP ...]        in the folder of the game; first: bash ../kit/build_tools.sh
What there is to translate stands in game.txt: its programs and libraries, and the lists of the game (each may be missing). Writes the images of the SPU programs below exe/ and generated/.
Steps: libraries (.prx -> .elf), images (the programs of the SPUs), ppu, spu. None named: all. --jobs N: threads of the PPU translator.
The same recipe for a player's PC is launcher/code/prepare.txt."""
import subprocess, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent)); import game_file, where
K = where.enter(); a = sys.argv[1:]; jobs = []; G = game_file.of().as_it_lies()      # with the version of a program that the player may bring, if that one lies in exe
if '--jobs' in a: i = a.index('--jobs'); jobs = a[i:i + 2]; del a[i:i + 2]
STEPS = ('libraries', 'images', 'ppu', 'spu'); want = a or STEPS
if set(want) - set(STEPS): sys.exit(__doc__)
def run(*c):
    r = subprocess.run([str(x) for x in c])
    if r.returncode: sys.exit(f'stopped with {r.returncode}: ' + ' '.join(map(str, c)))
def py(*c): run(sys.executable, '-I', '-B', '-X', 'utf8', *c)
careful = ['--careful-waits'] if G.game.careful_waits else []
def ppu(*c): run(Path('build/tools/ppu.exe').resolve(), *c, *careful, *jobs)
def given(what, option, name):                                         # a list of the game: which one is used, or that there is none, is always said. One that game.txt names has to be there
    if not name: print(f'{what}: no list {option[2:]}, game.txt names none', flush=True); return []
    if not Path(name).exists(): sys.exit(f'{what}: game.txt names {name}, but it is not there')
    n = sum(1 for l in Path(name).read_text('utf8').splitlines() if l.split(';')[0].strip()) if Path(name).suffix == '.txt' else 0
    print(f'{what}: {option[2:]} from {name}' + (f', {n} lines' if n else '' if Path(name).suffix != '.txt' else ', which is empty'), flush=True); return [option, name]
elf = lambda x: x.file.removesuffix('.prx') + '.elf'; system = sorted({str(Path(x.file).parent.as_posix()) for x in G.libraries})
if len(system) > 1: sys.exit(f'the libraries have to lie in one folder, not in {" and ".join(system)}')
PIECES = 'exe/spu_files'; pieces = [x.file for x in G.data if Path(x.file).exists()]      # programs for SPUs in files of their own, which the game loads to any place. The player's recipe does the same (launcher/code/prepare.txt)
if 'libraries' in want:
    for x in G.libraries: py(K / 'tools/ppu/link_prx.py', x.file, f'0x{x.place:08X}', elf(x))
if 'images' in want:
    if system: py(K / 'tools/scan/spu_library.py', f'{system[0]}/spu', *(f'{Path(elf(x)).stem}={x.place:X}' for x in G.libraries))
    for x in G.programs: py(K / 'tools/scan/spu_programs.py', x.file, x.spu, *(['--policies-apart'] if G.spu.policies_apart else []))
    if pieces: py(K / 'tools/scan/spu_files.py', *pieces, PIECES)
if 'ppu' in want:
    for k, x in enumerate(G.programs): ppu(x.file, x.code, *(['--program', game_file.space_of(x)] if k else []), *given(f'program {x.name}', '--hooks', x.hooks), *given(f'program {x.name}', '--patches', x.patches))
    for x in G.libraries: ppu('--module', x.name, x.imports_from, elf(x), f'generated/{x.name}')
if 'spu' in want: py(K / 'tools/spu/translate.py', *given('SPU programs', '--sizes', G.spu.sizes), *given('SPU programs', '--natives', G.spu.natives), *given('SPU programs', '--repairs', G.spu.repairs), *(['--programs', len(G.programs)] if len(G.programs) > 1 else []), *(x.spu for x in G.programs), *(f'{s}/spu' for s in system), *([PIECES] if pieces else []), 'generated/spu')
