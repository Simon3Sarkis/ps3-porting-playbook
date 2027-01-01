"""Whose folder is it? Several ports have this same setup, and each of them looks for installations of its own: in Steam's list, beside the download, where the player points at. A folder that holds another game is never installed into (30 December 2026: a file ~setup/busy that every finished
installation left behind was enough to count as "ours", and one game was installed over another one, whose program and data were deleted)"""
import json, os, re
from pathlib import Path
import ps3
NEW, LIST, MOVING = '~setup', 'files.json', 'moving.json'; OURS, OTHER, NOBODY = 'ours', 'other', ''
MARK, BUSY = 'at work', 'busy'      # in NEW, as long as an installation is not finished. MARK has the name of the game in it. BUSY: the same of all setups before 30 December 2026, empty, and it stayed for ever; those setups take every folder with it for their own, so no FILE of ours may have that name any more. While we are at work a FOLDER of that name lies there: a setup of old cannot open it, so it does not begin beside us, and does not take it for its mark
def text(p, n=1 << 20):
    try:
        with open(p, encoding='utf8', errors='replace') as f: return f.read(n)
    except OSError: return ''
def of_list(j, g):                                                     # the list of an installation: by the name in it, else (all lists before 30 December 2026) by its files. None: it does not say
    if not isinstance(j, dict): return None
    p, F = j.get('program'), j.get('files'); return (OURS if p == g.PROGRAM else OTHER) if isinstance(p, str) and p else (OURS if g.PROGRAM in F else OTHER) if isinstance(F, dict) and F else None
def read(p):                                                           # {} for everything that is no list
    try: r = json.loads(Path(p).read_text('utf8')); return r if isinstance(r, dict) else {}
    except (OSError, ValueError): return {}
def whose(d, g):
    """OURS, OTHER, or NOBODY: nothing in it tells. First what is certain, then what a broken-off first installation leaves; there any sign of another game counts more than one of ours"""
    d = Path(d); w = d / NEW
    if r := of_list(read(d / LIST), g): return r
    L = read(w / MOVING).get('list'); t = text(d / 'setup/game/game.py'); setup = (OURS if re.search(r'''(['"])''' + re.escape(g.PROGRAM) + r'\1', t) else OTHER) if t else None      # setup: the one of the installation
    if isinstance(L, dict) and not L.get('program') and setup: return setup      # an old setup was cut off, perhaps over another game: as long as that game's own setup lies there, it is that game's
    if r := of_list(L, g): return r                                    # switched off while the files took their places
    if b := text(w / MARK, 200).strip(): return OURS if b == g.PROGRAM else OTHER
    start = (d / 'start.sh').exists()
    if start and (d / g.PROGRAM).is_file(): return OURS
    if setup: return setup                                             # the list and the program are lost, the setup of the installation is still there
    if start and any((d / n).exists() for n in (LIST, NEW, 'setup', 'player')): return OTHER      # a start.sh alone may be anybody's
    signs = []; you = os.environ.get('USER', ''); titles = {g.TITLE, g.TITLE.replace(you, 'you') if len(you) > 2 else g.TITLE}      # setup.txt does not tell the player's name (app.Log)
    for n in ('setup.txt', 'setup.before.txt'):
        if m := re.search(r'(?m)^(?:\d\d:\d\d:\d\d )?(.+?) \d+(?:\.\d+)+: version .*, into ', text(d / 'player' / n)): signs.append(m[1] in titles)
    try:
        with open(d / 'data/game/disc/PS3_GAME/PARAM.SFO', 'rb') as f: t = ps3.sfo(f.read(1 << 16)).get('TITLE_ID')
        if t: signs.append(t in (g.TITLE_ID, *getattr(g, 'SAME_DISCS', ())))
    except OSError: pass
    return OTHER if False in signs else OURS if signs else NOBODY
def unfinished(d): return any((Path(d) / NEW / n).is_file() for n in (MARK, BUSY, MOVING))
def begun(d, g):                                                       # an installation of ours, finished or not
    d = Path(d)
    try:
        w = whose(d, g); there = unfinished(d)
        if w == OURS: return there or (d / LIST).is_file() or ((d / 'start.sh').is_file() and (d / g.PROGRAM).is_file())      # with its list it is ours, also when the program was lost
        return w == NOBODY and there and not strangers(d)              # broken off by an older setup so early that it does not say whose it is
    except OSError: return False                                       # a folder that nobody may look into
def strangers(d): d = Path(d); return [p.name for p in d.iterdir() if p.name not in (NEW, 'player', 'new version') and not (p.name == 'data' and (d / NEW).is_dir())]
