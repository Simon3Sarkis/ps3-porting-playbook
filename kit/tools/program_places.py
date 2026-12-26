"""Where the card programs lie that a game keeps without a head in packed files, for the file that game.txt names below [pictures] places (places.inc if it names none yet).
     python ../kit/tools/program_places.py ARCHIVES_FOLDER STORE/programs_met [more programs_met ...] [--jobs N] [--names .ENDING]
The game is played first: the runtime keeps the programs that draws used and that were in none of the game's files ("programs_met", in the store of the shaders). This looks for each of them in every .psarc below the folder (vertex programs
byte for byte; fragment programs without the sixteen bytes behind an instruction that has a constant: the game writes there) and writes file names and numbers of bytes: no program text, nothing that belongs to the game. What the list has
already stays in it. Of all files that hold a program the ones are taken that together are quickest to unpack. The runtime checks every place by the number of the program, so a wrong one costs a moment and nothing else.
--names: only files with this ending are looked at (sounds and films are most of an archive and hold no programs)."""
import re, struct, sys, zlib
from multiprocessing import Pool
from pathlib import Path
def programs(path):                                                    # programs.cpp, pack_programs: a head of 40 bytes (the store's), how many; each: bytes of text, 32 bytes of head, text
    d = Path(path).read_bytes()[40:]; n, = struct.unpack_from('<I', d); at = 4; r = []
    for _ in range(n): size, = struct.unpack_from('<I', d, at); r.append((d[at + 14] != 0, d[at + 36:at + 36 + size])); at += 36 + size
    return r
def pattern(fragment, t):
    if not fragment: return re.escape(t)
    o = b''; i = 0
    while i < len(t):
        w = t[i:i + 16]; o += re.escape(w); i += 16
        if any(w[4 * k + 1] & 3 == 2 for k in (1, 2, 3)): o += b'[\\s\\S]{16}'; i += 16      # the kind of a source are the two lowest bits of its word; the halves of a word are exchanged and stand big-endian, so they lie in its second byte
    return o
class Archive:                                                         # PSARC with zlib, as programs.cpp reads it
    def __init__(s, path):
        s.f = open(path, 'rb'); m, _, c, toc, row, n, s.block, _ = struct.unpack('>4sI4sIIIII', s.f.read(32))
        if m != b'PSAR' or c != b'zlib': raise ValueError(f'{path}: not an archive that this reads')
        t = s.f.read(toc - 32); w = 2 if s.block <= 1 << 16 else 3 if s.block <= 1 << 24 else 4; b = lambda a, k: int.from_bytes(t[a:a + k], 'big'); s.files = [(b(i * row + 16, 4), b(i * row + 20, 5), b(i * row + 25, 5)) for i in range(n)]; s.sizes = [b(a, w) for a in range(n * row, len(t) - w + 1, w)]; s.names = [''] + s.read(0).decode('utf8', 'replace').split('\n')
    def read(s, i):
        k, size, at = s.files[i]; s.f.seek(at); o = []; have = 0
        while have < size:
            full = min(s.block, size - have); n = s.sizes[k] or full; k += 1; x = s.f.read(n); o.append(x if n == full else zlib.decompress(x)); have += full
        return b''.join(o)
def look(job):
    path, i, want = job; a = Archive(path); d = a.read(i); r = []
    for k, (first, p) in want.items():
        at = d.find(first)
        while at >= 0:
            if re.compile(p).match(d, at): r.append((k, at)); break
            at = d.find(first, at + 1)
    return a.names[i], a.files[i][1], r
def main():
    a = sys.argv[1:]; jobs = 8
    if '--jobs' in a: i = a.index('--jobs'); jobs = int(a[i + 1]); del a[i:i + 2]
    ending = ''
    if '--names' in a: i = a.index('--names'); ending = a[i + 1].lower(); del a[i:i + 2]
    if len(a) < 2: sys.exit(__doc__)
    sys.path.insert(0, str(Path(__file__).resolve().parent)); import game_file, where; g = game_file.of(where.need_game()); named = g.pictures and g.pictures.places; out = where.GAME / (named or 'places.inc'); old = {(n, int(x)) for n, x in re.findall(r'\{ "([^"]+)", (\d+) \}', out.read_text('utf8'))} if out.exists() else set()
    want = {}
    for p in a[1:]:
        for f, t in programs(p): q = pattern(f, t); want.setdefault(q, (t[:16], q))
    want = dict(enumerate(want.values())); print(len(want), 'programs that were met'); todo = []
    for p in sorted(Path(a[0]).rglob('*.psarc')): x = Archive(p); todo += [(f[1], str(p), i) for i, f in enumerate(x.files) if i and f[1] >= 64 and x.names[i].lower().endswith(ending)]
    todo = [(p, i, want) for _, p, i in sorted(todo, reverse=True)]; by = {}
    with Pool(jobs) as pool:
        for name, size, hits in pool.imap_unordered(look, todo, 1): by.update({name: (size, dict(hits))} if hits else {})
    have = set()
    for n, at in old:
        if n in by: have |= {k for k, x in by[n][1].items() if x == at}
    left = {k for _, h in by.values() for k in h} - have; lost = len(want) - len(left | have); new = set(); used = {n for n, _ in old}
    def cover(cost):                                                   # one file after the other, always the one that brings most for its size; then without those that the others make unnecessary
        need = set(left); take = []
        while need: n = max(sorted(by), key=lambda n: len(need & by[n][1].keys()) / cost(n)); take.append(n); need -= by[n][1].keys()
        for n in sorted(take, key=lambda n: -by[n][0]):
            if n not in used and left <= {k for m in take if m != n for k in by[m][1]}: take.remove(n)
        return take
    best = min((cover(lambda n: 1 if n in used else x + by[n][0]) for x in (1e5, 3e6, 3e7, 1e9)), key=lambda t: sum(by[n][0] for n in t if n not in used))
    for n in best: got = left & by[n][1].keys(); new |= {(n, by[n][1][k]) for k in got}; left -= got
    rows = sorted(old | new); out.write_text('constexpr ProgramPlace kPlaces[] = {                                    // made by tools/program_places.py: files in the archives of the game and places in them where a card program begins. Nothing of the game itself\n' + ''.join(f'{{ "{n}", {x} }},\n' for n, x in rows) + '};\n', 'utf8', newline='\n')
    print(f'{len(rows)} places in {len({n for n, _ in rows})} files ({sum(by[n][0] for n in {n for n, _ in rows} if n in by) / 1e6:.0f} MB unpacked), {len(new)} new, {lost} programs not found: {out}'); named or print('game.txt does not name this list yet, so it is not used: [pictures] places = places.inc')
if __name__ == '__main__': main()
