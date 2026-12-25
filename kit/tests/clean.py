"""Does the kit name a game? python ../kit/tests/clean.py [--short] [--write]        in the folder of a finished game; reads only (--write: only docs/STILL_OF_TM.md)
Looks through every file of the kit, and the names of the files, for what belongs to the game of this folder, and names every hit with file and line:
  words       the game's own list tests/kit_words.txt, which never lies in the kit; and out of its game.txt: title, title id, names of the program, sums, names of its data files
  addresses   every number that is an address in the game's lists and sources, or at which a function of its translated program begins, or to which a call returns (generated/)
Allowed is only what docs/STILL_OF_TM.md lists: the file in its tables, with who takes it out, and each word with its number of times under "Every allowed hit". An error is a hit that is not allowed, one more than allowed, a
file that is listed and gone, and an allowance that nothing needs any more. --short prints only those. --write brings "Every allowed hit" up to date, only for files that already stand in the tables.
kit_words.txt, one per line, ` ;` begins an explanation:   word REGULAR EXPRESSION (large and small letters are the same)   number N (is no address, though it looks like one)   fine FILE WORD (belongs to somebody else)
It cannot see an offset inside an object of the game, the number of an SPU program, or a habit without a word: those are found by reading."""
import collections, re, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools')); import game_file, where; K, G = where.KIT, where.need_game(); g = game_file.of(G); LIST = K / 'docs/STILL_OF_TM.md'; HEAD = '## Every allowed hit'
THIRD = ('third_party/', 'launcher/third_party/'); CONSOLE = {'eboot.bin', 'param.sfo', 'trophy.trp', 'usrdir', 'ps3_game', 'tropdir'}; NAMES = 'tools/nid/names.txt'      # pieces of others; names of the console; names of system calls: numbers there are no addresses
own = G / 'tests/kit_words.txt'; words, numbers, fine = [], set(), set()
if not own.exists(): sys.exit(f'{own} is not there: the words of the game that must never stand in the kit')
for n, l in enumerate(own.read_text('utf8').splitlines(), 1):
    l = re.sub(r'(?:^|\s);.*$', '', l).strip()
    if not l: continue
    kind, _, v = l.partition(' '); v = v.strip()
    if kind == 'word' and v: words.append(v)
    elif kind == 'number' and v: numbers.add(v)
    elif kind == 'fine' and ' ' in v: fine.add(tuple(v.split(' ', 1)))
    else: sys.exit(f'{own.name}, line {n}: not word, number or fine: {l}')
said = {g.game.title, g.game.title_id, g.game.program, g.game.short_name, *(x.sha1 for x in g.plain()), *(h for _, _, h in (g.update.package if g.update else []))}
for p in [x['from'][1] for x in g.data] + [p for _, p in g.disc.sample + (g.update.must_have if g.update else [])]: said |= {x for x in p.split('/')[-2:] if x.lower() not in CONSOLE and '.' in x or re.fullmatch(r'NP[A-Z]{2}\d{5}_00', x)}
WORDS = re.compile('(?i)' + '|'.join(words + [re.escape(x) for x in sorted(said, key=len, reverse=True)]))
def hexes(t): return {int(x, 16) for x in re.findall(r'\b(?:0x)?([0-9A-Fa-f]{5,8})\b', t)}
def end_of(p): return max((int(m, 16) for m in re.findall(r'kTextEnd = 0x(\w+)', p.read_text())), default=0)
mine = set(); starts = set(); last = 0
for f in [*(G / n for x in g.programs for n in (x.hooks, x.patches) if n), *(G / 'src').glob('*.cpp'), *(G / 'src').glob('*.h')]:
    if '_shaders' not in f.name: mine |= {x for x in hexes(f.read_text('utf8')) if 0x40000 < x < 0x2000000 and x & 0xFFFF}
for x in g.programs:
    for f in sorted((G / x.code).glob('ppu_*')): starts |= {int(a or b, 16) for a, b in re.findall(r'TM_FUNC\(f_(\w{8})\);|c\.lr = 0x(\w+);', f.read_text())}
if not starts: sys.exit('the translated program is not there: tools/translate_game.py first')
plain = lambda x: not x & 0xFFF or not x + 1 & 0xFFF                    # 40000, 7FFFF: sizes and masks
hits = []                                                              # (file, line, word); line 0: the name of the file itself
for p in sorted(K.rglob('*')):
    r = p.relative_to(K).as_posix()
    if not p.is_file() or r.startswith(THIRD) or '__pycache__' in r or p == LIST: continue
    hits += [(r, 0, m[0]) for m in WORDS.finditer(r) if (r, m[0]) not in fine]; b = p.read_bytes()
    try: t = b.decode('utf8')
    except UnicodeDecodeError: hits += [(r, 1, m[0]) for m in WORDS.finditer('\n'.join((b.decode('latin1'), b.decode('utf-16-le', 'ignore'), b[1:].decode('utf-16-le', 'ignore')))) if (r, m[0]) not in fine]; continue      # no text: the words only, as plain and as Windows' wide letters
    for n, l in enumerate(t.splitlines(), 1):
        hits += [(r, n, m[0]) for m in WORDS.finditer(l) if (r, m[0]) not in fine]
        if r == NAMES or '_shaders' in p.name: continue                 # compiled shaders: numbers without a meaning here
        for m in re.finditer(r'(?<![0-9A-Za-z#])(?:0x|f_|loop_L|L)?([0-9A-Fa-f]{5,8})(?=u?\b)', l):
            x = int(m[1], 16)
            if (x in mine or x in starts and x > 0x20000) and not plain(x) and re.search(r'[0-9]', m[1]) and m[0] not in numbers: hits.append((r, n, m[0]))
page = LIST.read_text('utf8') if LIST.exists() else ''; tables, _, exact = page.partition(HEAD); listed = set(re.findall(r'(?m)^\| `([^`]+)` \|', tables)); allowed = collections.Counter()
for r, v in re.findall(r'(?m)^- `([^`]+)`: (.*)$', exact):
    for w, n in re.findall(r'`([^`]+)`(?: x(\d+))?', v): allowed[r, w] += int(n or 1)
found = collections.Counter((r, w) for r, _, w in hits)
if '--write' in sys.argv:
    by = collections.defaultdict(list); [by[r].append(f'`{w}`' + (f' x{n}' if n > 1 else '')) for (r, w), n in sorted(found.items()) if r in listed]
    LIST.write_text(tables.rstrip('\n') + f'\n\n{HEAD}\nWritten by `tests/clean.py --write`. A file may hold these words so many times, and no other word of the game.\n\n' + ''.join(f'- `{r}`: {", ".join(v)}\n' for r, v in sorted(by.items())), 'utf8', newline='\n'); print(f'{len(by)} files with {sum(n for (r, _), n in found.items() if r in listed)} hits written into {LIST.name}'); sys.exit()
bad = 0; seen = collections.Counter()
for r, n, w in hits:
    seen[r, w] += 1; ok = r in listed and seen[r, w] <= allowed[r, w]; bad += not ok
    if not ok or '--short' not in sys.argv: print(f'{"allowed    " if ok else "NOT ALLOWED"} {r}{f", line {n}" if n else ", its name"}: {w}')
for (r, w), n in sorted(allowed.items()):
    if found[r, w] < n: bad += 1; print(f'NOT NEEDED  {r}: {w} is allowed {n} times and there {found[r, w]} times (--write)')
for r in sorted(x for x in listed if not (K / x).exists()): bad += 1; print(f'GONE        {r} is listed')
print(f'{len(hits)} hits in {len({r for r, _, _ in hits})} files of the kit, {len(WORDS.pattern.split("|"))} words, {len(mine | starts)} addresses; {len(listed)} files are listed; {bad} wrong'); sys.exit(bool(bad))
