"""Where the game may go, the entries in the menu and in Steam, and whether it runs. Only the player's own folders; Steam makes its entry itself."""
import json, os, re, shutil, subprocess, time
from pathlib import Path
import whose
from words import _
HOME = Path(os.environ.get('HOME', '/')); BIN = Path(__file__).resolve().parents[1]; GOOD = ('ext4', 'btrfs', 'f2fs', 'xfs', 'zfs', 'ext3', 'bcachefs', '9p')      # programs can be started from these
def outside(**more):                                                   # the environment for programs of the system: without our own libraries
    e = {k: v for k, v in os.environ.items() if k not in ('LD_LIBRARY_PATH', 'PYTHONHOME', 'PORT_LD', 'PORT_PRELOAD', 'PORT_PYTHON')}
    for n, was in (('LD_LIBRARY_PATH', 'PORT_LD'), ('LD_PRELOAD', 'PORT_PRELOAD')):
        if os.environ.get(was): e[n] = os.environ[was]
    return e | more
def mounts():                                                          # {place: (kind, options)}
    r = {}
    for l in open(os.environ.get('PORT_MOUNTS', '/proc/mounts'), encoding='utf8', errors='replace'): x = l.split(); r[re.sub(r'\\(\d{3})', lambda m: chr(int(m[1], 8)), x[1])] = (x[2], x[3].split(','))
    return r
def mount_of(p):
    p = str(Path(p).resolve()); M = mounts(); best = max((m for m in M if p == m or p.startswith(m.rstrip('/') + '/')), key=len, default='/'); return best, *M.get(best, ('?', []))
def usable(p):                                                         # why the game cannot be put there; '' = it can
    q = Path(p)
    while not q.exists(): q = q.parent
    _m, kind, opt = mount_of(q)
    if not q.is_dir(): return _('This is a file, not a folder.')
    if not os.access(q, os.W_OK): return _('This folder cannot be written to.')
    if 'noexec' in opt or kind in ('vfat', 'exfat', 'ntfs', 'ntfs3', 'fuseblk', 'msdos'): return _('Programs cannot be started from this drive ({k}). Use the device itself, or an SD card that the Steam Deck has formatted.', k=kind)
    return ''
def another_game(p, g): return _('Another game is installed in this folder. Nothing was changed. Choose an empty or a new one.') if whose.whose(p, g) == whose.OTHER else ''
def others_things(p, g):                                               # a folder that is not empty and holds no installation of ours, finished or not: files of the same name would be written over
    p = Path(p); return another_game(p, g) or (_('This folder has other files in it. Choose an empty or a new one.') if p.is_dir() and whose.whose(p, g) != whose.OURS and whose.strangers(p) else '')
def cards(): U = os.environ.get('USER', ''); return [Path(m) for m, (k, o) in mounts().items() if k in GOOD and 'noexec' not in o and any(str(m).startswith(x) and str(m) != x.rstrip('/') for x in ('/run/media/', '/media/', '/mnt/')) and os.access(m, os.W_OK) and not str(m).startswith('/mnt/wsl')]
def deck():
    try: return Path('/sys/devices/virtual/dmi/id/product_name').read_text().strip() in ('Jupiter', 'Galileo')
    except OSError: return False
def gaming_mode(): return os.environ.get('XDG_CURRENT_DESKTOP', '').lower() == 'gamescope' or bool(os.environ.get('GAMESCOPE_WAYLAND_DISPLAY')) or os.environ.get('SteamGamepadUI') == '1'
def label(p):
    c = next((c for c in cards() if c == p or c in Path(p).parents), None); return (_('SD card "{n}"', n=c.name) if deck() else _('drive "{n}"', n=c.name)) if c else (_('Steam Deck itself') if deck() else _('this PC'))
def shown(p):                                                          # a folder as the player knows it
    p = Path(p)
    try: return '~/' + p.relative_to(HOME).as_posix() if p != HOME else _('your home folder')
    except ValueError: return str(p)
class Desk:
    def __init__(self, game): self.g = game
    def installed_at(self, d): return whose.begun(d, self.g)          # begun and not finished counts too; a folder of another game never
    def not_here(self, d): return usable(d) or others_things(d, self.g)      # why the game cannot be installed there; '' = it can
    def from_steam(self):                                              # folders of start.sh that Steam's list of other programs names. Only read
        for f in (HOME / '.local/share/Steam/userdata').glob('*/config/shortcuts.vdf'):
            try: b = f.read_bytes()
            except OSError: continue
            for m in re.finditer(rb'(?i)\x01exe\0([^\0]*)\0', b):
                p = Path(m[1].decode('utf8', 'replace').strip('"'))
                if p.name == 'start.sh' and p.is_absolute(): yield p.parent
    def remembered(self):                                              # where this download has installed to, and where our entry in the menu leads: places of the player's own choice
        r = []
        try: r.append(Path((BIN / 'place.txt').read_text('utf8').strip()))
        except OSError: pass
        try: m = re.search(r'(?m)^Path=(.+)$', self.menu_file().read_text('utf8')); m and r.append(Path(m[1]))
        except OSError: pass
        return [p for p in r if p.is_absolute() and p.is_dir()]
    def remember(self, to):
        try: (BIN / 'place.txt').write_text(str(to) + '\n', 'utf8')
        except OSError: pass
    def menu_file(self): return Path(os.environ.get('XDG_DATA_HOME') or HOME / '.local/share') / 'applications' / f'{self.g.PROGRAM}.desktop'
    def found(self):                                                   # installations of ours that are there, each once
        r, seen = [], set(); near = self.beside(); around = [*([near] if near else []), HOME, HOME / 'Games', *(c for m in cards() for c in (m, m / 'Games'))]
        for d in [*self.remembered(), *self.from_steam(), *(x for p in around for x in sorted(p.glob(self.g.FOLDER + '*')))]:
            try: q = d.resolve()
            except OSError: continue
            if q in seen or not self.installed_at(d) or not ((d / 'files.json').is_file() or whose.unfinished(d)): continue
            seen.add(q); r.append(d)
        return r
    def finished(self): return [d.resolve() for d in self.found() if whose.whose(d, self.g) == whose.OURS and all((d / n).is_file() for n in ('files.json', 'start.sh', self.g.PROGRAM))]      # those that can be played, for play.sh
    def place(self, base):                                             # base/NAME, or NAME-2 if something else has that name
        d = Path(base) / self.g.FOLDER; n = 2
        while d.exists() and (not d.is_dir() or others_things(d, self.g)): d = Path(base) / f'{self.g.FOLDER}-{n}'; n += 1
        return d
    def beside(self):                                                  # the folder in which the unpacked download lies, when the game can go there: first proposal on a desktop. None: setup of an installation, Gaming Mode, a drive without programs
        d = BIN.parent.parent
        if (BIN.parent / 'start.sh').is_file() or gaming_mode() or d in (Path('/'), HOME.parent) or BIN.parent.parent.name == 'unpacked' or (str(d) + '/').startswith(('/tmp/', '/var/tmp/', '/run/user/')) and not os.environ.get('PORT_TMP_IS_FINE'): return None
        try: _m, kind, _o = mount_of(d); return d if kind in GOOD and not usable(d) else None
        except OSError: return None
    def places(self): r = [p for p in (self.beside(), HOME, *cards()) if p]; return [p for i, p in enumerate(r) if p not in r[:i]]
    def running(self):
        for p in Path('/proc').glob('[0-9]*/exe'):
            try:
                if os.path.basename(os.readlink(p)).split(' ')[0] == self.g.PROGRAM: return True
            except OSError: pass
        return False
    # ---- entries
    def entry(self, to):                                               # the text of a .desktop file: name, picture, program
        q = lambda p: ('"' + re.sub(r'(["\\`$])', r'\\\1', str(p)).replace('%', '%%') + '"').replace('\\', '\\\\'); return f'[Desktop Entry]\nType=Application\nName={self.g.TITLE}\nExec={q(to / "start.sh")}\nPath={to}\nIcon={to / "icon.png"}\nTerminal=false\nCategories=Game;\nActions=setup;\n\n[Desktop Action setup]\nName={_("Set up again or repair")}\nExec={q(to / "start.sh")} --setup\n'
    def classic(self, to):                                             # the controls of the console from the first start on: the settings the game begins with, but with the values of game.CLASSIC and without buttons of its own
        try:
            L = []; part = ''
            for l in (to / 'settings_first.ini').read_text('utf8').splitlines():
                if l.startswith('['): part = l.strip()
                k = l.split('=')[0].strip()
                if part != '[buttons]': L.append(f'{k} = {self.g.CLASSIC[k]}' if '=' in l and k in self.g.CLASSIC else l)
            f = to / 'player/settings.ini'; f.parent.mkdir(exist_ok=True); f.write_text('\n'.join(L) + '\n', 'utf8')
        except OSError: pass                                           # then the game begins with the modern ones; the row in its settings changes them
    def write_entry(self, to): f = to / f'{self.g.TITLE}.desktop'; f.write_text(self.entry(to), 'utf8'); f.chmod(0o755); return f
    def menu(self, to):
        f = self.menu_file()
        try: f.parent.mkdir(parents=True, exist_ok=True); f.write_text(self.entry(to), 'utf8'); f.chmod(0o755); return True
        except OSError: return False
    def in_steam(self, to): return any(d == to or d.resolve() == to.resolve() for d in self.from_steam())
    def can_steam(self): return bool(shutil.which('steamos-add-to-steam')) and not os.environ.get('PORT_NO_STEAM')
    def steam(self, to):                                               # '' = it is there; else what to do by hand
        f = self.write_entry(to)
        if self.in_steam(to): return ''
        by_hand = _('To have it in Steam: menu "Games", "Add a Non-Steam Game to My Library", choose {GAME}, or "Browse" and this file: {p}', p=shown(f))
        if not self.can_steam(): return by_hand
        r = subprocess.run(['steamos-add-to-steam', str(f)], capture_output=True, text=True, env=outside(), timeout=60)
        if r.returncode: return by_hand
        for _i in range(40):                                           # Steam writes its list a little later
            if self.in_steam(to): return ''
            time.sleep(.5)
        return by_hand
