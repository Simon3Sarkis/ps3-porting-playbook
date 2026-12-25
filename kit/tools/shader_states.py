"""The list of pipelines that goes with the port (the file that game.txt names below [pictures] states; states.inc if it names none yet), out of what was learned by playing.
     python ../kit/tools/shader_states.py [STORE/learned ...]      adds what is new in these files to the list (without files: only checks the list and writes it anew)
The file "learned" lies in the store of the shaders (build/run/shaders). A state is 44 numbers: hashes of a vertex and a fragment program, and the registers their shaders and the pipeline depend on (struct Recipe in pipes.h).
No program text, no constants, no names, nothing that belongs to the game."""
import re, struct, sys
from pathlib import Path
N = 44; sys.path.insert(0, str(Path(__file__).resolve().parent)); import game_file, where
NAMED = game_file.of(where.need_game()).pictures.states; LIST = where.GAME / (NAMED or 'states.inc')
HEAD = 'constexpr u32 kStates[][44] = {                                         // made by tools/shader_states.py out of what was learned by playing: programs as numbers, registers (struct Recipe in pipes.h). Nothing of the game itself\n'
def old():
    rows = []
    for m in re.finditer(r'^\{ ?([^{}]*?),? ?\}', LIST.read_text(), re.M) if LIST.exists() else ():
        w = [int(x, 0) for x in m[1].split(',') if x.strip()]; rows.append(tuple(w + [0] * (N - len(w))))
    return [r for r in rows if any(r)]
def learned(path):
    d = Path(path).read_bytes(); magic, version, k0, k1, check, words, _ = struct.unpack_from('<IIQQQII', d); w = struct.unpack_from(f'<{words}I', d, 40)
    if magic != 0x56535854 or w[0] != N: sys.exit(f'{path} is not a list of learned states of this version')
    return [w[i:i + N] for i in range(1, len(w), N)]
def sane(r): return len(r) == N and all(0 <= x < 1 << 32 for x in r) and (r[34] <= 4) and not (any(r[:2]) ^ any(r[2:4]))     # targets; both programs or none
rows = old(); had = len(rows); seen = set(rows)
for p in sys.argv[1:]:
    new = [tuple(r) for r in learned(p)]; add = [r for r in new if r not in seen]; print(f'{p}: {len(new)} states, {len(add)} new'); seen.update(add); rows += add
bad = [r for r in rows if not sane(r)]
if bad: sys.exit(f'{len(bad)} states make no sense, the first: {bad[0]}')
rows.sort()
def text(r):
    r = list(r)
    while r and not r[-1]: r.pop()
    return '{ ' + ','.join(hex(x) if x > 9 else str(x) for x in r) + ' },\n'
LIST.write_text(HEAD + ''.join(map(text, rows)) + '};\n' if rows else HEAD + '{ 0 } };\n', newline='\n'); print(f'{len(rows)} states in {LIST} ({had} before)'); NAMED or print('game.txt does not name this list yet, so it is not used: [pictures] states = states.inc')
