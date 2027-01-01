"""Everything in one folder: looks through it and says what of the game is there, what is wrong with it and what is missing. Only looks, changes nothing.
Four lines: game, rpcs3, system, update. What is not in the folder but on this device (the player's RPCS3 with its system software and update, an installed version of ours) is found too, and the line says where."""
import json, os, re, shutil, time
from pathlib import Path
import build, desk, opened, ps3, rpcs3, whose
from words import _, size
OK, WARN, NONE, BAD = 'ok', 'warn', 'none', 'bad'                       # none: not there
class Line:
    def __init__(self, state=NONE, text='', at=None, more='', **k): self.state, self.text, self.at, self.more = state, text, at, more; self.__dict__.update(k)
    def __bool__(self): return self.state in (OK, WARN)
def head(p, n=32):
    with open(p, 'rb') as f: return f.read(n)
SKIP = {'proc', 'sys', 'dev', 'lost+found', '.git', 'node_modules', 'dev_flash', 'dev_flash2', 'dev_flash3', 'dev_hdd1', 'compatdata', 'shadercache', '__pycache__'}
class Finder:
    def __init__(self, game, folder, home=None, tell=lambda where, n: None, stop=lambda: False, seconds=25, deep=6, only_here=False, not_in=()):
        self.g, self.top, self.home, self.tell, self.stop, self.seconds, self.deep, self.only_here = game, Path(folder), Path(home or os.environ.get('HOME', '/')), tell, stop, seconds, deep, only_here
        self.discs, self.packs, self.pups, self.programs, self.updates, self.installed, self.notes, self.others = [], [], [], [], [], [], [], []; self.x_program, self.x_other, self.x_packs, self.x_rights, self.x_cut = None, False, {}, {}, {}; self.count = 0; self.seen = set(); self.enough = False; self.open, self.open_other, self.open_names = {}, {}, opened.names(game); self.not_in = {Path(p).resolve() for p in not_in}
    changed_update = None                                              # open_other: libraries of a make that was not tested, taken only when nothing better is there
    # ---- walking
    def walk(self):
        t0 = time.time(); now = [(self.top, 0)]
        while now:
            after = []
            for d, n in now:
                if self.stop(): raise ps3.Stopped
                if time.time() - t0 > self.seconds or self.count > 30000: self.enough = True; return
                self.folder(d, n, after)
            now = after
    def folder(self, d, deep, after):
        try: s = d.stat(); E = sorted(os.scandir(d), key=lambda e: e.name.lower())
        except OSError: return
        if (s.st_dev, s.st_ino) in self.seen or d.resolve() in self.not_in: return      # links in a circle; our own tools
        self.seen.add((s.st_dev, s.st_ino)); self.count += 1; self.tell(str(d), self.count); names = {e.name for e in E}
        if self.ours(d, names): return
        if 'PS3_GAME' in names: self.discs.append(self.disc(d, deep)); names.discard('PS3_GAME')
        elif 'PARAM.SFO' in names and 'USRDIR' in names: self.update(d); return
        for e in E:
            try: is_dir, is_file = e.is_dir(), e.is_file()
            except OSError: continue
            p = Path(e.path)
            if is_dir:
                if e.name in SKIP or (e.name in ('PS3_GAME', 'PS3_UPDATE')) or (e.name.startswith('.') and e.name not in ('.config', '.var')): continue
                if d.name == 'game' and d.parent.name == 'dev_hdd0' and e.name != self.g.TITLE_ID: continue
                if deep < self.deep: after.append((p, deep + 1))
            elif is_file: self.file(p, deep)
    def ours(self, d, names):                                          # an installed version of ours
        if not {'start.sh', 'files.json'} <= names or not ({self.g.PROGRAM} & names): return False
        self.installed.append(d); return True
    # ---- single files
    def file(self, p, deep=0):
        n = p.name.lower()
        try:
            if self.of_the_extra(p, n): return
            if n in self.open_names and self.loose(p, n): return
            if n.endswith('.iso'): self.discs.append(self.disc(p, deep))
            elif n.endswith(('.iso.0', '.iso.001', '.66600')): self.sounds(p) and self.discs.append(Line(BAD, _('"{n}" is cut into pieces. They have to be joined into one .iso first.', n=p.name), p, rank=50))
            elif n.endswith('.pkg'):
                try: k = ps3.Package(p)
                except ps3.NotRight:
                    if self.g.TITLE_ID.lower() in n: self.notes.append(_('"{n}" is damaged or was not downloaded to the end. Get it again.', n=p.name))
                    return
                self.packs.append(k)
            elif n.endswith('.pup'): self.pups.append(self.system(p))
            elif 'rpcs3' in n and (n.endswith('.appimage') or rpcs3.is_appimage(p)): self.programs.append(self.program(p))
            elif n.startswith('rpcs3') and n.endswith('.appimage.part'): self.programs.append(Line(BAD, _('"{n}" was not downloaded to the end. Get it again.', n=p.name), p))
            elif n.startswith('rpcs3') and n.endswith(('win64.7z', 'msvc.7z', '.exe')): self.programs.append(Line(BAD, _('"{n}" is the RPCS3 for Windows. The one for Linux is needed (.AppImage).', n=p.name), p))
            elif n.endswith(('.zip', '.rar', '.7z')) and self.sounds(p): self.discs.append(Line(BAD, _('"{n}" is an archive. Unpack it first.', n=p.name), p, rank=40))
        except OSError as e: self.sounds(p) and self.discs.append(Line(BAD, _('"{n}" cannot be read: {e}', n=p.name, e=e.strerror or e), p, rank=30))
    # a program or a library that is unlocked already, lying there by itself. only: nothing but the tested one
    def loose(self, p, n, only=False):
        r = False
        for x in self.open_names[n]:
            if x[4] in self.open or x[0][0] == 'system' and p.parent.name == 'external' and p.parents[1].name == 'sys': continue      # an installed system software has a line of its own
            s = opened.at(self.g, x, p)
            if s == opened.YES: self.open[x[4]] = p; r = True
            elif s == opened.OTHER and not only: self.open_other.setdefault(x[4], p); r = True
        return r
    def changed(self, x): n = x[0][1].rpartition('/')[2]; return _('{f} here is unlocked already, but it was changed (patched), or it belongs to another version.', f=n), _('The port is made from the update as its maker gave it out.') if x[0][0] == 'update' else _('The port is made from the disc as it is. Choose a copy of it that nobody has changed.')
    # What the player may bring besides (game.py: EXTRA): another version of the game's program, packages of the console's shop and their licence files
    def of_the_extra(self, p, n):
        X = getattr(self.g, 'EXTRA', None)
        if not X: return False
        if n.endswith('.rap') and p.stat().st_size == 16: self.x_rights.setdefault(p.stem, p); return True
        if n.endswith('.pkg'):
            try: k = ps3.Package(p)
            except ps3.NotRight: return False
            if k.content not in X['packages']: return False
            k.called = X['packages'][k.content]; (self.x_packs if k.whole() else self.x_cut).setdefault(k.content, k); return True
        if not self.x_program and p.stat().st_size == X['bytes']:
            if ps3.digest(p) == X['sha1']: self.x_program = p; return True
            self.x_other = True
        return False
    def the_extra(self):
        X = self.g.EXTRA; have = [k for i, k in self.x_packs.items() if i in self.x_rights]; bare = [k.called for i, k in self.x_packs.items() if i not in self.x_rights]; join = lambda v: ', '.join(v); torn = [k.called for i, k in self.x_cut.items() if i not in self.x_packs]; half = _('Not complete, get it again: {l}.', l=join(torn)) if torn else ''
        if self.x_program and have: return Line(OK, join(k.called for k in have) + ('. ' + _('Without {l}: the licence file (.rap) is missing.', l=join(bare)) if bare else '') + ('. ' + half if half else ''), Path(os.path.commonpath([p.parent for p in (self.x_program, *(k.at for k in have))])), program=self.x_program, packages=have, rights={k.content: self.x_rights[k.content] for k in have}, bytes=sum(k.bytes for k in have))
        if not (self.x_program or self.x_packs or self.x_other or torn): return Line(NONE, _('Not found here. The game is installed without it.'), more=X['about']())
        lacks = ([] if self.x_program else [_('the updated program of the game that lies there is another version') if self.x_other else _('the updated program of the game')]) + ([] if torn and not self.x_packs else [_('the packages (.pkg)')] if not self.x_packs else [_('the licence files (.rap)')] if not have else []); return Line(NONE, ' '.join(t for t in (_('Missing: {l}.', l=join(lacks)) if lacks else '', half) if t), more=X['about']())
    def sounds(self, p): return any(w in re.sub(r'[ _.\-]', '', p.name.lower()) for w in (*self.g.SOUNDS_LIKE, self.g.TITLE_ID.lower()))      # what cannot be looked into says something by its name only
    def disc(self, p, deep=0):
        g = self.g; image = p.is_file(); words = dict(n=p.name); mine = (g.TITLE_ID, *getattr(g, 'SAME_DISCS', ()))      # SAME_DISCS: other regions' numbers of the very same game
        try:
            with (ps3.Iso(p, only_head=True) if image else ps3.Folder(p)) as d:
                n = d.find('PS3_GAME/PARAM.SFO')
                if not n: return Line(BAD if self.sounds(p) else NONE, _('"{n}" is not a PlayStation 3 disc.', **words), p, rank=20)
                s = ps3.sfo(d.read(n, 1 << 16)); of = s.get('TITLE_ID') or ps3.disc_id(d)
                if not s:
                    if of and of not in mine: self.others.append(of); return Line(NONE, '', p, rank=10)
                    return Line(BAD, _('"{n}" is encrypted. A decrypted copy of your disc is needed: an .iso, or a folder with PS3_GAME in it. The program that copied your disc can usually save it decrypted too.', **words) if image else _('The copy in "{n}" is not complete: PARAM.SFO cannot be read.', **words), p, rank=80)
                if of not in mine:
                    if any(w in s.get('TITLE', '').lower().replace(' ', '') for w in g.SOUNDS_LIKE): return Line(BAD, _('"{n}" is another edition of {GAME}: {id}. The port is made from the edition {mine} and works only with that one.', n=p.name, id=of, mine=' / '.join(mine)), p, rank=70)
                    self.others.append(s.get('TITLE') or of); return Line(NONE, '', p, rank=10)
            with (ps3.Iso(p) if image else ps3.Folder(p)) as d:
                if image and d.size < d.end: raise ps3.NotRight('cut')
                absent = d.name_rightly(getattr(g, 'DISC_NAMES', ()))
                for n, size_ in g.SAMPLE:
                    q = opened.place(g, d, n)
                    if not q: return Line(BAD, _('The copy is damaged or not complete: {f} is missing.', f=n), p, rank=90)
                    if d.bytes(q) != size_ and not opened.is_open(d.read(q, 32)) and not opened.open_data(g, d, n, q): return Line(BAD, _('The copy is damaged or not complete: {f} has another size than on the disc.', f=n), p, rank=90)      # one that is unlocked already has another length
                if opened.head_of(d.read(opened.place(g, d, g.SAMPLE[0][0]), 32)) == opened.NONE: raise ps3.NotRight('encrypted')
                if gone := ps3.lacking(d, g): return Line(BAD, _('The copy is damaged or not complete: {f} has another size than on the disc.', f=gone[0]) if gone[1] else _('The copy is damaged or not complete: {f} is missing.', f=gone[0]), p, rank=90)
                absent += [n for size_, n, *_s in getattr(g, 'DISC_NAMES', ()) if n in d.files and d.bytes(n) != size_ and not opened.is_open(d.read(n, 32)) and not opened.open_data(g, d, n, n)] if image else []; absent = [n for n in absent if '/USRDIR/' in n and n not in getattr(g, 'INSTEAD', {})]
                if image and absent: return Line(BAD, _('The copy is damaged or not complete: {f} is missing.', f=absent[0]), p, rank=90)
                open_, x = opened.inside(g, 'disc', lambda n, most: d.read(q, most) if (q := opened.place(g, d, n)) and (most == 32 or d.bytes(q) <= most) else None)
                if x: t, more = self.changed(x); return Line(BAD, t, p, more, rank=95)
                bytes_ = sum(d.bytes(n) for n in d.files if not n.startswith('PS3_UPDATE/'))
            return Line(OK, (g.EDITION if of == g.TITLE_ID else f'{g.TITLE} ({of})') + ': ' + (_('a disc image') if image else _('a folder')), p, rank=100 - deep / 100, bytes=bytes_, image=image, open=open_)
        except OSError as e: return Line(BAD, _('"{n}" cannot be read: {e}', n=p.name, e=e.strerror or e), p, rank=30)
        except ps3.NotRight as e:
            w = str(e)
            if w == 'no_image' and not self.sounds(p): return Line(NONE, '', p, rank=5)
            return Line(BAD, {'encrypted': _('"{n}" is encrypted. A decrypted copy of your disc is needed: an .iso, or a folder with PS3_GAME in it. The program that copied your disc can usually save it decrypted too.', **words), 'cut': _('"{n}" ends too early: the copy is not complete.', **words), 'no_image': _('"{n}" is not a disc image, or it is encrypted.', **words)}.get(w, _('"{n}" is damaged: its list of files cannot be read.', **words)), p, rank=85)
    def system(self, p):
        try: v = ps3.system_version(p)
        except ps3.NotRight as e: return Line(BAD, _('"{n}" is not complete. Get it again.', n=p.name) if str(e) == 'cut' else _('"{n}" is not the PS3 system software, or it is damaged. Get it again.', n=p.name), p)
        if v in self.g.SYSTEMS: return Line(OK, _('Version {v}. The setup installs it by itself, only for this game.', v=v), p, version=v, pup=True)
        return Line(WARN, _('Version {v}. The game is tested with {t}; with this one it may not work.', v=v or '?', t=self.g.SYSTEMS_TEXT), p, version=v, pup=True)
    def program(self, p):
        if rpcs3.is_appimage(p) and not rpcs3.whole(p): return Line(BAD, _('"{n}" was not downloaded to the end. Get it again.', n=p.name), p)
        m = re.search(r'-(\d{4,6})-', p.name); return Line(OK, _('It decrypts the game, once, on this device. Nothing in it is changed.'), p, build=int(m[1]) if m else 0)
    def update(self, d):
        g = self.g
        try: s = ps3.sfo((d / 'PARAM.SFO').read_bytes())
        except OSError: return
        if s.get('TITLE_ID') != g.TITLE_ID or not g.UPDATE: return
        v = ps3.short(s.get('APP_VER', '')); whole = all((d / n).is_file() and ((d / n).stat().st_size == z or opened.is_open(head(d / n))) for n, z in g.UPDATE_SAMPLE) if v == g.UPDATE else False
        if v != g.UPDATE: self.notes.append(_('Update {v} is installed in RPCS3, but {w} is needed.', v=v or '?', w=g.UPDATE)); return
        if not whole: self.notes.append(_('Update {v} in "{p}" is not complete.', v=v, p=d)); return
        open_, x = opened.inside(g, 'update', lambda n, most: head(d / n, most) if (d / n).is_file() else None)
        if x: self.changed_update = self.changed(x); return
        self.updates.append(Line(OK, _('Version {v}, installed.', v=v), d, folder=True, open=open_, bytes=sum(f.stat().st_size for f in d.rglob('*') if f.is_file())))
    # ---- the rest of this device: what another of our games has unlocked or brought, and the player's RPCS3
    def of_ours(self):                                                 # the library: found by its name in the list of files of an installation, taken only if it is the tested one. The game itself is never taken from there
        want = {n: [x for x in X if x[0][0] == 'system'] for n, X in self.open_names.items()}; h = self.home; B = [h, h / 'Games', *(c for m in (desk.cards() if h == desk.HOME else ()) for c in (m, m / 'Games'))]; D = []
        for b in B:
            try: D += [d for d in sorted(b.iterdir()) if not d.name.startswith('.') and (d / 'start.sh').is_file() and (d / 'files.json').is_file()]
            except OSError: pass
        for d in [*D, *(desk.Desk(self.g).from_steam() if h == desk.HOME else ())]:
            F = whose.read(d / whose.LIST).get('files')
            for f in F if isinstance(F, dict) else ():
                n = f.rpartition('/')[2].lower()
                if f.startswith('data/exe/') and '..' not in f and want.get(n): self.loose(d / f, n, True)
    def brought(self, P):                                              # RPCS3 and the system software that the setup of another game has downloaded
        for b in (self.top, self.top.parent, self.home / 'Downloads', self.home / 'Desktop', self.home / 'Games'):
            try: D = [b / 'Downloaded', *sorted(b.glob('*/Downloaded'))]
            except OSError: continue
            for d in D:
                try: L = sorted(d.iterdir()) if d.is_dir() else []
                except OSError: continue
                for p in L:
                    if 'rpcs3' in p.name.lower() and p.is_file() and rpcs3.is_appimage(p): P.append(p)
                    elif p.suffix.lower() == '.pup' and 'pup' not in self.away and (l := self.system(p)).state == OK: self.away['pup'] = l
    def outside(self):
        self.away = {}
        if self.only_here: return
        self.of_ours(); h = self.home; P = []; self.brought(P)
        for d in (h / 'Applications', h / 'AppImages', h / 'Downloads', h / 'Desktop', h / '.local/bin', h / 'Games', h / 'Emulation/tools/launchers', Path('/opt')):
            try: P += [p for p in sorted(d.iterdir()) if 'rpcs3' in p.name.lower() and p.is_file() and rpcs3.is_appimage(p)]
            except OSError: pass
        if (w := shutil.which('rpcs3')) and not Path(w).is_symlink() and open(w, 'rb').read(4) == b'\x7fELF': P.append(Path(w))
        P = [p for p in (self.program(p) for p in P) if p]
        if P: self.away['rpcs3'] = max(P, key=lambda l: (l.build, l.at.stat().st_mtime)); self.away['rpcs3'].text = _('Your own RPCS3, found on this device. Nothing in it is changed.')
        for c in rpcs3.config_of(self.home):
            if not c.is_dir(): continue
            f = rpcs3.drive(c, 'dev_flash'); v = rpcs3.system_of(f)
            if v and 'system' not in self.away: good = v in self.g.SYSTEMS; self.away['system'] = Line(OK if good else WARN, _('Version {v}, already installed in your RPCS3.', v=v) if good else _('Version {v}. The game is tested with {t}; with this one it may not work.', v=v, t=self.g.SYSTEMS_TEXT), f, version=v, pup=False)
            u = rpcs3.drive(c, 'dev_hdd0') / 'game' / self.g.TITLE_ID; n = len(self.updates)
            if (u / 'PARAM.SFO').is_file(): self.update(u)
            if len(self.updates) > n: self.away['update'] = self.updates.pop()
            g = next(filter(None, (rpcs3.game_places(c, t) for t in (self.g.TITLE_ID, *getattr(self.g, 'SAME_DISCS', ())))), None)
            if g and g.exists() and 'game' not in self.away:
                l = self.disc(g)
                if l: l.text += '. ' + _('Your RPCS3 knows where it is.'); self.away['game'] = l
    # ---- the four lines
    def look(self):
        top = self.top
        if not top.is_dir(): return dict(game=Line(NONE, _('This folder is not there any more.')), rpcs3=Line(), system=Line(), update=Line(), note='', open={})
        self.walk(); self.outside(); g = self.g; r = {}; A = self.away; good = [l for l in self.discs if l]
        first = lambda *v: next(l for l in v if l is not None)      # not "or": a line that says what is wrong counts as no
        r['game'] = first(max(good, key=lambda l: l.rank, default=None), A.get('game'), max((l for l in self.discs if l.state == BAD), key=lambda l: l.rank, default=None), Line(NONE, _('{GAME} was not found here.') + (' ' + _('Other games are here: {l}.', l=', '.join(dict.fromkeys(self.others[:3]))) if self.others else ''), more=g.WHAT_TO_BRING()))
        def best(v, k): m = max((l for l in v if l), key=k, default=None); return m if m is not None else next((l for l in v if l.state == BAD), None)
        S = [x for x in opened.all_of(g) if x[0][0] == 'system']
        r['system'] = first(best(self.pups, lambda l: (l.state == OK, l.version)), Line(NONE, _('The PS3 system software was not found.') if not S else _('One file of the PS3 system software is missing: {l}.', l=S[0][1]) if len(S) == 1 else _('Some files of the PS3 system software are missing: {l}.', l=', '.join(x[1] for x in S)), more=_('Free from Sony: on playstation.com, look for "PS3 system software update". Put the file PS3UPDAT.PUP into the folder as it is.')))
        if 'pup' in A and r['system'].state != OK: r['system'] = A['pup']
        if 'system' in A and not (r['system'].state == OK and A['system'].state != OK): r['system'] = A['system']
        rest = {k: p for k, p in self.open_other.items() if k not in self.open}; other = bool(rest) and r['system'].state != OK and all(x[4] in self.open or x[4] in rest for x in S)
        if other: self.open.update(rest)
        if S and all(x[4] in self.open for x in S): r['system'] = Line(WARN if other else OK, _('{l}: unlocked already. Nothing else of it is needed.', l=', '.join(x[1] for x in S)) if not other else _('{l}: unlocked already, but not as tested: from another version than {t}, or changed. It may not work.', l=', '.join(x[1] for x in S), t=self.g.SYSTEMS_TEXT), self.open[S[0][4]].parent, pup=False, version='')
        r['open'] = self.open; p = best(self.programs, lambda l: l.build); q = A.get('rpcs3'); r['rpcs3'] = p if p else first(q, p, Line(NONE, _('RPCS3 was not found.'), more=_('It decrypts the game on this device, once: this port has no keys. Free from rpcs3.net, the version for Linux (.AppImage). Put the file into the folder as it is.')))
        if p and q and q.build > p.build: r['rpcs3'] = q
        r['update'] = self.the_update(A) if g.UPDATE else None
        if hasattr(g, 'encrypted') and not (r['rpcs3'] and (r['system'] or not S)):      # nothing here can unlock a program: a copy that is unlocked already goes before a nearer one that is not. With an RPCS3: the nearest
            E = g.encrypted(g.version_of(True if r['update'] else None)); shut = lambda l, where: any(x[0][0] == where and x[4] not in (getattr(l, 'open', None) or ()) and x[4] not in self.open for x in E)
            if r['game'] in good: r['game'] = min(good, key=lambda l: (shut(l, 'disc'), -l.rank))
            if r['update'] in self.updates: r['update'] = min(self.updates, key=lambda l: shut(l, 'update'))
        r['extra'] = self.the_extra() if getattr(g, 'EXTRA', None) else None; r['installed'] = self.installed; r['note'] = _('This is a very big place, and not every folder was looked at. Choose a folder nearer to the game.') if self.enough and not r['game'] else ''; r['folders'] = self.count; return r
    def the_update(self, A):
        g = self.g
        if self.updates: return self.updates[0]
        use, gone = [], []
        for v, bytes_, sum_ in g.PACKAGES:                             # of two the whole one, and before that the one that Sony's list knows
            K = [k for k in self.packs if k.title == g.TITLE_ID and k.version == v]; k = max(K, key=lambda k: (k.whole(), k.sum == sum_), default=None)
            if k is None: gone.append(ps3.short(v))
            elif not k.whole(): return Line(BAD, _('Package {v} is not complete. Get it again.', v=ps3.short(v)), k.at) if 'update' not in A else A['update']
            else: use.append(k)
        if not gone: top = Path(os.path.commonpath([k.at.parent for k in use])); return Line(OK, _('Version {v}, in its {n} packages. RPCS3 unpacks them during the installation.', v=g.UPDATE, n=len(use)), top, folder=False, packages=use, bytes=sum(k.bytes for k in use))
        if 'update' in A: return A['update']
        if self.changed_update: return Line(BAD, self.changed_update[0], None, self.changed_update[1])
        if use: return Line(BAD, _('The update is not complete: missing {l}. All {n} packages are needed.', l=', '.join(gone), n=len(g.PACKAGES)), use[0].at.parent, g.UPDATE_HELP())
        return Line(NONE, _('Update {v} was not found.', v=g.UPDATE) + ' ' + (self.notes[0] if self.notes else '' if build.needs_update(g) else _('The game works without it.')), more=g.UPDATE_HELP())
