"""From the player's files to the installed game, in steps. Every step remembers what it has done (work/done.json, objects.txt), so a stopped installation goes on where it was.
Everything is made in FOLDER/~setup; the installed version stays as it is until all of it is there. Then the new files take their places, the list files.json last: without it the folder counts as not complete.
files.json: {version, game, recipe, made, program, files: {name: [bytes, CRC-32, (time)]}}, the same as the Steam Deck add-on wrote it."""
import glob, hashlib, json, os, re, shutil, struct, subprocess, sys, threading, time, zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import child, opened, ps3, rpcs3, whose
from words import _, size
NEW = '~setup'; LIST = 'files.json'; MOVING = 'moving.json'
class No(Exception): pass                                              # a sentence for the player
from ps3 import Stopped
def crc(p, also=None, step=lambda n: None):
    c = 0
    with open(p, 'rb') as f:
        while b := f.read(1 << 20): c = zlib.crc32(b, c); also and also.write(b); step(len(b))
    return c
def below(d): return sorted(p for p in Path(d).rglob('*') if p.is_file() and not p.is_symlink())
def listed(d):                                                         # the list of an installation, or {}
    try: r = json.loads((Path(d) / LIST).read_text('utf8')); return r if isinstance(r, dict) and isinstance(r.get('files'), dict) else {}
    except (OSError, ValueError): return {}
def write(p, b):                                                       # whole or not at all
    p = Path(p); p.parent.mkdir(parents=True, exist_ok=True); q = p.with_name(p.name + '~part')
    with open(q, 'wb') as f: f.write(b); f.flush(); os.fsync(f.fileno())
    os.replace(q, p)
def free(p):
    p = Path(p)
    while not p.exists(): p = p.parent
    return shutil.disk_usage(p).free
def memory():                                                          # bytes that are free now
    m = re.search(r'MemAvailable:\s*(\d+)', Path('/proc/meminfo').read_text()); return int(m[1]) * 1024 if m else 4 << 30
def jobs_now():                                                        # a compiler takes up to 0.7 GB; one processor stays for the player when there are more than eight
    n = len(os.sched_getaffinity(0)); return max(1, min(n if n <= 8 else n - 1, int(memory() / 0.8e9), int(os.environ.get('PORT_JOBS') or 999)))
class Refused(No): """the folder holds another game: our mark does not stay there"""
def another(): return _('Another game is installed in this folder. Nothing was changed. Choose an empty or a new one.')
def unlocking_over(to, g):
    """What a setup that was ended by force while RPCS3 unlocked something has left: files of ours in ~setup/rpcs3/in, and what RPCS3 noted. Only in an installation of this game, and not while another window is at work there"""
    to = Path(to); w = to / NEW; own = w / 'rpcs3/own'; at = w / 'rpcs3/in'; L = [p for n in ('RPCS3.log*', 'TTY.log') for p in own.rglob(n)] if own.is_dir() else []
    if not (at.is_dir() or L) or not whose.begun(to, g): return
    import fcntl; mark = w / whose.MARK; new = not mark.exists()
    with open(mark, 'a') as b:
        try:
            fcntl.flock(b, fcntl.LOCK_EX | fcntl.LOCK_NB)
            if (w / whose.BUSY).is_file():
                with open(w / whose.BUSY, 'a') as o: fcntl.flock(o, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError: return
        shutil.rmtree(at, ignore_errors=True); [p.unlink(missing_ok=True) for p in L]; new and mark.unlink()
def finish_moving(to, g, mine=False):
    """The last step of an installation: the finished files of ~setup/new take their places. What is to be done is written down before (moving.json), so it can be done again from any point: when the device was switched off in the middle, the next start of the setup finishes it. mine: we hold the lock. Whose folder it is, is asked here once more: from here on files are replaced and deleted.
    Without the lock (somebody only looks) nothing is deleted: that waits in moving.json for the next installation. And nothing is deleted at all by the plan of a setup before 30 December 2026: it may have been at work over another game, then "gone" has that game's files. -> the files that were left for this reason"""
    to = Path(to); w = to / NEW; f = w / MOVING
    if not f.is_file(): return []
    if (of := whose.whose(to, g)) != whose.OURS:
        if mine and of == whose.OTHER: f.unlink(); raise Refused(another())
        return []
    p = whose.read(f)
    if not mine and not p.get('put') and not p.get('links') and (to / LIST).is_file(): return []      # everything has its place, only the deleting waits
    import fcntl
    with open(w / whose.MARK, 'a') as b:
        if not mine:
            try:
                fcntl.flock(b, fcntl.LOCK_EX | fcntl.LOCK_NB)
                if (w / whose.BUSY).is_file():
                    with open(w / whose.BUSY, 'a') as o: fcntl.flock(o, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except OSError: return []                                  # another window is at it
        p = whose.read(f)
        if whose.of_list(p.get('list'), g) != whose.OURS: return []
        old = p['list'].get('program') != g.PROGRAM; wait = [] if old else p['gone']; left = [*p.get('left', []), *(p['gone'] if old else [])]; gone = wait if mine else []      # wait: may be deleted, by an installation
        new = w / 'new'; (to / LIST).unlink(missing_ok=True)           # from here to the end the folder counts as not complete
        for n in p['put']:
            if (new / n).is_file(): (to / n).parent.mkdir(parents=True, exist_ok=True); os.replace(new / n, to / n)
        for n, at in p['links'].items(): t = to / n; t.unlink(missing_ok=True); t.parent.mkdir(parents=True, exist_ok=True); os.symlink(at, t)
        for n in gone: (to / n).is_file() and (to / n).unlink()
        for d in sorted({q for n in gone for q in Path(n).parents if q.parts}, key=lambda q: -len(q.parts)):      # folders that are empty now
            try: (to / d).rmdir()
            except OSError: pass
        write(to / LIST, json.dumps(p['list'], indent=0).encode()); os.sync()
        left = [n for n in left if (to / n).is_file()]
        if mine: left and write(w / 'left.json', json.dumps(left).encode()); f.unlink()
        else:
            try: write(f, json.dumps(p | dict(put=[], links={}, gone=wait, left=left)).encode())      # the old setup may still lie in this folder: it must not find the names either
            except OSError: pass                                       # no room for it: the same once more at the next start
            [(w / n).is_file() and (w / n).unlink() for n in (whose.MARK, whose.BUSY)]
        return left
def needs_update(g): return bool(g.UPDATE) and (getattr(g, 'UPDATE_NEEDED', False) or hasattr(g, 'version_of') and g.version_of(None) == g.UPDATE)       # the port is made for the program of the update: without it there is nothing to install. Other games go on without theirs, as they came on the disc
class Install:
    """game: game.py; bin: our folder with tools; to: where it goes; parts: the lines of find.py (game, rpcs3, system, update), None = not there.
    tell(step name, share 0..1 of all, detail, seconds left or None); stop(); log(text)"""
    def __init__(self, game, bin_, to, parts, tell=lambda *a: None, stop=lambda: False, log=print, jobs=None, shaders=True, extra=None):
        self.g, self.bin, self.to, self.parts, self._tell, self.stop, self.log, self.jobs, self.shaders, self.extra = game, Path(bin_), Path(to), parts, tell, stop, log, jobs, shaders, extra
        self.bad = set(); self.work = self.to / NEW; finish_moving(self.to, game); self.had = {} if whose.whose(self.to, game) == whose.OTHER else listed(self.to); self.at = 'rpcs3'; self.t0 = time.time(); self.moved = {}; self.version = game.version_of(self.use_update())
        if getattr(game, 'EXTRA', None) and (parts.get('extra') or self.has_kept()): self.version = game.EXTRA['version']      # what the player brought once stays
    # ---- what the player may bring besides (game.py: EXTRA). It lies with the player's things, for it is theirs, and an update of the port leaves it there
    def kept(self): return self.to / 'player/extra' / self.g.EXTRA['kept']
    def has_kept(self):                                                # a damaged one does not count: the disc's own takes its place
        try: return hashlib.sha1(self.kept().read_bytes()).hexdigest() == self.g.EXTRA['sha1']
        except OSError: return False
    def packs_to_do(self):
        x = self.parts.get('extra'); return [k for k in x.packages if not self.unpacked(k)] if x else []
    def unpacked(self, k):                                             # remembered file by file: one that is gone or has another size since is unpacked again
        try: L = (self.to / 'player/extra' / f'{k.content}.txt').read_text('utf8').splitlines(); return L[0] == str(k.bytes) and len(L) > 1 and all((self.to / 'player/dev_hdd0/game' / self.g.TITLE_ID / l.partition(' ')[2]).stat().st_size == int(l.partition(' ')[0]) for l in L[1:])
        except (OSError, ValueError, IndexError): return False
    def make_extra(self):
        x = self.parts.get('extra')
        if not x: return
        P, K = self.to / 'player', self.kept(); K.parent.mkdir(parents=True, exist_ok=True); L = self.packs_to_do()
        for k in L:                                                    # all of them first: nothing is half done because of a bad one
            self.tell(0, k.called)
            if not k.right(): raise No(_('{w} is damaged: what is in it does not match its own checksum. Get it again, or take "{f}" out of the folder: then the game is installed without it.', w=k.called, f=k.at.name))
        for i, k in enumerate(L):
            got = self.rp.install_packages([k], lambda s, v: self.tell((i + .9 * s) / len(L), k.called))
            here = [f'{p.stat().st_size} {p.relative_to(got).as_posix()}\n' for p in below(got)]
            for p in below(got): t = P / 'dev_hdd0/game' / self.g.TITLE_ID / p.relative_to(got); t.parent.mkdir(parents=True, exist_ok=True); os.replace(p, t)
            write(K.parent / f'{k.content}.txt', (f'{k.bytes}\n' + ''.join(here)).encode())
        for n, p in x.rights.items(): t = P / 'dev_hdd0/home/00000001/exdata' / f'{n}.rap'; t.parent.mkdir(parents=True, exist_ok=True); write(t, p.read_bytes())
        b = x.program.read_bytes()
        if hashlib.sha1(b).hexdigest() != self.g.EXTRA['sha1']: raise ps3.NotRight('extra')
        write(K, b)                                                    # last of all: from now on it counts
    # ---- what is there already
    def update_needed(self): return needs_update(self.g)
    def use_update(self): return bool(self.parts.get('update')) or (not self.parts.get('game') and self.old_part('data/game/update/PARAM.SFO')) or (self.g.UPDATE and self.had.get('game') == self.g.UPDATE)
    def old_part(self, name): return name not in self.bad and name in self.had.get('files', {}) and (self.to / name).is_file()
    def have_disc(self): return self.have('data/game/disc/', len(getattr(self.g, 'DISC_NEEDED', ())) or self.g.DISC_FILES)
    def have(self, prefix, least=1):                                   # asked often: ten thousand files are looked at once only
        k = (prefix, id(self.had), len(self.bad)); c = self.__dict__.setdefault('_seen', {})
        if k not in c: c[k] = self.have_now(prefix, least)
        return c[k]
    def have_now(self, prefix, least=1):                                   # the installed version has these files already, all of them (by their sizes)
        F = {n: v for n, v in self.had.get('files', {}).items() if n.startswith(prefix)}
        D = 'data/game/disc/'; plan = None
        def size_(n):
            nonlocal plan
            try: return (self.to / n).stat().st_size
            except OSError:
                if n.startswith(D) and plan is None: plan = self.names_plan() or ps3.true_names({m[len(D):]: v[0] for m, v in F.items() if m.startswith(D)}, getattr(self.g, 'DISC_NAMES', ()), lambda m: self.sum_of(self.to / D / m, self.had['files'][D + m][0]))[0]      # some versions wrote no plan down
                b = plan.get(n[len(D):]) if n.startswith(D) else None  # broken off while the names were put right: it lies under its new one already, and the list learns of that in names_rightly
                if not b: raise
                return (self.to / D / b).stat().st_size
        try: return len(F) >= least and not any(n in self.bad for n in F) and all(size_(n) == v[0] for n, v in F.items())
        except OSError: return False
    def sum_of(self, p, n):
        try:
            with open(p, 'rb') as f: k = min(n, 65536); a = f.read(k); f.seek(n - k); return ps3.ends_sum(a, f.read(k))
        except OSError: return -1
    def names_plan(self):                                              # {old name: new name} of names_rightly, if it was broken off
        try: r = json.loads((self.work / 'names.json').read_text('utf8')); return {a: b for a, b in r.items() if isinstance(b, str)} if isinstance(r, dict) else {}
        except (OSError, ValueError): return {}
    def lacks(self):                                                   # which of the player's things this installation still needs
        r = []; v = self.version; code = self.code_fits(); E = {Path(x[3]).name for x in self.g.encrypted(v)}; exe = not self.to_unlock()
        if not self.have_disc() and not self.parts.get('game'): r.append('game')
        if self.version == self.g.UPDATE and not self.have('data/game/update/') and not self.parts.get('update'): r.append('update')
        if not exe or (self.version == self.g.UPDATE and not self.have('data/game/update/') and not getattr(self.parts.get('update'), 'folder', False)):
            if not self.parts.get('rpcs3'): r.append('rpcs3')
            if any(x[0][0] == 'system' for x in self.to_unlock()) and not self.parts.get('system'): r.append('system')
        elif self.packs_to_do() and not self.parts.get('rpcs3'): r.append('rpcs3')
        return r
    def to_decrypt(self): return [x for x in self.g.encrypted(self.version) if x[0][0] != 'extra' and not (self.old_part('data/' + x[3]) and self.old_right(x))]      # what is not there yet, or not right
    def to_unlock(self): return [x for x in self.to_decrypt() if not self.is_open(x)]      # of these what RPCS3 has to do
    def is_open(self, x):                                              # unlocked already: in the copy, in the update, by itself, or in what is installed here
        (where, name), sha = x[0], x[4]; p = self.parts.get(dict(disc='game').get(where, where))
        if sha in (self.parts.get('open') or {}): return True
        if where not in ('disc', 'update'): return False
        if p: return sha in getattr(p, 'open', ())
        return opened.at(self.g, x, self.to / 'data/game' / where / name) == opened.YES
    def old_right(self, x):
        try: b = (self.to / 'data' / x[3]).read_bytes()
        except OSError: return False
        return hashlib.sha1(b).hexdigest() == x[4] or (x[5] == 'library' and ps3.library(b, x[4])[0] == 'other' and crc(self.to / 'data' / x[3]) == self.had['files']['data/' + x[3]][1])
    def recipe(self):                                                  # everything of ours that the compiled code depends on, and the player's program
        if not hasattr(self, '_recipe'):
            c = 0
            for p in [*(p for d in ('ppu', 'spu', 'scan') for p in below(self.bin / 'tools' / d) if p.suffix != '.txt' or p.name == self.g.CHANGES[self.version] or p.name not in self.g.CHANGES.values()), *below(self.bin / 'include'), *below(self.bin / 'code'), self.bin / 'llvm/bin/clang', self.bin / (self.g.PROFILE(self.version) or 'none')]:
                if p.is_file() and '__pycache__' not in p.parts: c = zlib.crc32(p.name.encode() + crc(p).to_bytes(4, 'little'), c)
            self._recipe = f'{zlib.crc32(repr((self.g.FLAGS, self.g.GROUPS, self.g.LINK, self.g.EBOOT[self.version])).encode(), c):08x}L'
        return self._recipe
    def code_fits(self):
        try: s = (self.to / self.g.CODE).stat(); key = (s.st_size, s.st_mtime_ns, id(self.had))
        except OSError: return False
        if getattr(self, '_fits', (None,))[0] != key: self._fits = (key, self.code_is_right())
        return self._fits[1]
    def code_is_right(self):
        if self.g.CODE in self.bad or self.had.get('recipe') != self.recipe() or not self.old_part(self.g.CODE): return False
        v = self.had['files'][self.g.CODE]; p = self.to / self.g.CODE; return p.stat().st_size == v[0] and crc(p) == v[1]
    def need(self):                                                    # bytes that it still takes on this drive
        n = self.g.WORK_ROOM; l = self.parts.get('game'); same = lambda p: os.stat(p).st_dev == os.stat(next(q for q in (self.to, *self.to.parents) if q.exists())).st_dev
        if l and not self.have_disc(): n += max(0, l.bytes - sum(p.stat().st_size for p in below(self.to / 'data/game/disc'))) if getattr(l, 'image', True) or not same(l.at) else 0
        elif not l and not self.have_disc(): n += self.g.DISC_BYTES
        u = self.parts.get('update')
        if u and not self.have('data/game/update/'): n += 2 * u.bytes
        n += 2 * sum(k.bytes for k in self.packs_to_do())
        return max(self.g.WORK_ROOM // 12, n - sum(p.stat().st_size for p in below(self.work)) if self.work.is_dir() else n)      # what an earlier try has made already
    # ---- steps
    def tell(self, share, detail=''):
        if self.stop(): raise Stopped
        S = self.g.SECONDS; names = list(S); k = names.index(self.at); before = sum(S[n] for n in names[:k] if n not in self.moved); now = S[self.at]; self.share = share
        done = sum(self.plan[n] for n in names[:k]) + self.plan[self.at] * share; all_ = sum(self.plan.values()) or 1; real = time.time() - self.begun
        left = None
        if share > .02 and real > 4: left = real * (1 - share) / share if self.at in ('compile', 'disc') else self.plan[self.at] * self.speed * (1 - share)
        if left is not None: left += self.speed * sum(self.plan[n] for n in names[k + 1:])
        self._tell(self.at, min(1, done / all_), detail, left)
    def begin(self, name):
        if self.stop(): raise Stopped
        self.at, self.begun = name, time.time(); self.log(f'step {name}'); self.tell(0)
    def end(self):
        real = time.time() - self.begun; p = self.plan[self.at]
        if p > 20 and real > 5: self.speed = max(.2, min(5, .5 * self.speed + .5 * real / p))      # this device is faster or slower than the Deck
        self.log(f'step {self.at}: {real:.1f} s')
    def run(self):
        g = self.g; self.speed = 1.0; w = self.work; self.finished = self.refused = False; self.only_ours(); w.mkdir(parents=True, exist_ok=True); self.lock()
        try:
            self.only_ours(); finish_moving(self.to, g, True); self.left = self.read_left(); self.had = listed(self.to)
            if self.left: self.log(f'{len(self.left)} files that an older setup wanted to delete were left, they may be of another game: ' + ', '.join(self.left[:20]))
            self.names_rightly(); self.repair and self.look_for_damage(); lacks = self.lacks(); hurt = sorted(n for n in self.bad if n.startswith('data/game/'))
            if hurt and set(lacks) & {'game', 'update'}: raise No(_('A file of the game is damaged: {f}. Repair needs your copy of the game: put it into the folder and look again.', f=hurt[0]))
            if lacks: raise No(_('Something is missing: {l}', l=', '.join(lacks)))
            need, room = self.need(), free(self.to)
            if room < need: raise No(_('There is not enough room: {n} are needed, {f} are free.', n=size(need), f=size(room)))
            self.done = self.read_done(); code_old = self.code_fits(); self.plan = dict(g.SECONDS); upd = self.version == g.UPDATE; have_upd = self.have('data/game/update/')
            exe_old = all(self.old_part('data/' + x[3]) and self.old_right(x) for x in g.encrypted(self.version))
            todo = self.to_unlock()
            if not todo: self.plan['rpcs3'] = self.plan['decrypt'] = 0
            if not upd or have_upd or getattr(self.parts.get('update'), 'folder', False): self.plan['update'] = 0
            made_old = code_old and exe_old and self.have('data/exe/', len(g.encrypted(self.version)) + 1)      # what the translators lay beside the programs: the game reads it at every start
            if code_old: self.plan['compile'] = 0
            if made_old: self.plan['translate'] = 0
            if self.have_disc(): self.plan['disc'] = 0
            if not self.shaders: self.plan['shaders'] = 0
            if self.packs_to_do(): self.plan['update'] = 8 * len(self.packs_to_do())
            if not todo and self.plan['update']: self.plan['rpcs3'] = g.SECONDS['rpcs3']
            self.log(f'{g.TITLE} {g.VERSION}: version {self.version}, into {self.to.name}; over {self.had.get("version") or "nothing"}, {self.jobs or jobs_now()} jobs, plan {self.plan}')
            self.begin('rpcs3'); self.make_rpcs3(need_system=any(x[0][0] == 'system' for x in todo), need=bool(todo) or bool(self.plan['update'])); self.end()
            self.begin('update'); self.make_update(upd, have_upd); self.make_extra(); self.end()
            self.begin('decrypt'); self.make_exe(exe_old); self.end()
            self.begin('translate'); made_old or self.translate(); self.end()
            self.begin('compile'); code_old or self.compile(); self.end()
            self.begin('disc'); self.make_disc(); self.end()
            self.begin('finish'); self.finish(code_old, made_old); self.finished = True; self.end()
            self.begin('shaders'); self.shaders and self.make_shaders(); self.end(); self._tell('shaders', 1, '', 0)
        except Refused: self.refused = True; raise
        except child.Ended: raise Stopped from None
        except rpcs3.Failed as e: self.log(f'RPCS3: {e}: {e.said}'); raise No(self.rpcs3_words(e)) from e
        except ps3.NotRight as e: raise No(_('Your copy of the game cannot be read to the end. Is the drive still connected?')) from e
        except OSError as e:
            self.log(f'{type(e).__name__}: {e}')
            if e.errno in (28, 122): raise No(_('The drive is full. Make room and press INSTALL again: it goes on where it was.')) from e
            raise No(_('This device says: {e}', e=f'{e.strerror or e} ({os.path.basename(str(e.filename or ""))})')) from e
        finally: self.unlock()
    repair = refused = finished = False; left = ()
    def read_left(self):                                               # stays until an installation is finished, also when one is stopped before
        try: r = json.loads((self.work / 'left.json').read_text('utf8')); return [n for n in r if isinstance(n, str)] if isinstance(r, list) else []
        except (OSError, ValueError): return []
    def left_words(self): return _('{n} files of an earlier installation that was broken off were left in this folder: they may belong to another game.', n=len(self.left)) if self.left else ''
    def names_rightly(self):
        """An installation from an image whose first list has cut names (all setups before 29 December 2026 read only that one): the files lie there whole, but under names that the game does not ask for, and their folders in capitals too: sounds were missing. They get their true names, in the folder and in the list. It can be done again from any point"""
        W = getattr(self.g, 'DISC_NAMES', ()); D = 'data/game/disc/'; F = self.had.get('files', {}); at = self.to / D; plan = self.work / 'names.json'
        here = lambda: {n[len(D):]: v[0] for n, v in F.items() if n.startswith(D)}
        if not W or not here() or any(p.is_symlink() for p in (self.to / 'data', self.to / 'data/game', self.to / 'data/game/disc')): return      # behind a link lies the player's own copy
        sum_ = lambda n: self.sum_of(at / n, here_[n])
        def go(r):
            r = {a: b for a, b in r.items() if D + a in F and D + b not in F}; done, left, bad = ps3.rename_all(at, r)
            for a, b in done.items(): F[D + b] = F.pop(D + a)
            if done: write(self.to / LIST, json.dumps(self.had, indent=0).encode()); self.__dict__.pop('_seen', None); self.log(f'{len(done)} files of the disc have their right names now')
            if left: self.log(f'{len(left)} files of the disc keep their names, because another file is there already, which is not ours: {left[:6]}')
            if bad: self.log(f'{len(bad)} files of the disc could not get their names: {bad[:6]}')
            return not bad
        here_ = here()
        old = self.names_plan(); ok = go(old) if old else True      # broken off the last time: the names alone say no more which file is which, so it was written down before. It can also be a rest of another installation: only what the list of files still has counts
        here_ = here(); r, absent = ps3.true_names(here_, W, sum_)
        if r and ok: write(plan, json.dumps(r).encode()); ok = go(r)
        if ok: plan.unlink(missing_ok=True)
        if absent: self.log(f'{len(absent)} files of the disc are not in this installation: {sorted(absent)[:12]}')
    def look_for_damage(self):
        """Repair: every file is read. Nothing is deleted: what is damaged is made or fetched again and takes the place of the damaged one, or it is said what is needed for that"""
        self._tell('check', 0, _('Reading the installed files'), None); self.bad = set(wrong(self.to, lambda x: self._tell('check', x * .999, _('Reading the installed files'), None), self.stop)); L = self.had.get('files', {}); self.log(f'repair: {len(self.bad)} files are wrong: {sorted(self.bad)[:12]}')
        if self.bin.resolve() != (self.to / 'setup').resolve(): return   # this setup lies somewhere else and brings all of its own files
        for n in sorted(x for x in self.bad if x.startswith('setup/')):   # it runs from the installation itself: some of its files lie there twice
            q = self.to / n.removeprefix('setup/files/')
            if n.startswith('setup/files/') and q.is_file() and [q.stat().st_size, crc(q)] == L[n][:2]: write(self.to / n, q.read_bytes()); os.chmod(self.to / n, q.stat().st_mode); self.bad.discard(n)
            else: raise No(_('A file of the setup itself is damaged: {f}. Get the download once more and start the setup from there: it finds the game and repairs it.', f=n))
    def lock(self):
        import fcntl
        old = self.work / whose.BUSY; self._lock = open(self.work / whose.MARK, 'a+')      # a name in it is another window's until the lock is ours
        try:
            fcntl.flock(self._lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            if old.is_file():                                          # of an older setup: one that still works holds it
                with open(old, 'a') as b: fcntl.flock(b, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError: self._lock.close(); self._lock = None; raise No(_('{GAME} is being installed in this folder already, by another window.')) from None
        self._lock.seek(0); was = self._lock.read(200).strip()
        if was and was != self.g.PROGRAM and whose.whose(self.to, self.g) != whose.OURS: self._lock.close(); self._lock = None; raise No(another())
        if was != self.g.PROGRAM: self._lock.seek(0); self._lock.truncate(); self._lock.write(self.g.PROGRAM + '\n'); self._lock.flush(); os.fsync(self._lock.fileno())
        if old.is_file(): old.unlink()
        old.mkdir(exist_ok=True)                                       # keeps setups of old out while we work (whose.BUSY)
    def unlock(self):                                                  # a finished installation leaves no mark of an unfinished one behind
        if not self._lock: return
        try:
            old = self.work / whose.BUSY; old.is_dir() and old.rmdir()
            if self.finished or self.refused: (self.work / whose.MARK).unlink(missing_ok=True); self.work.rmdir()
        except OSError: pass
        self._lock.close(); self._lock = None
    def only_ours(self):
        if whose.whose(self.to, self.g) == whose.OTHER: raise Refused(another())
    def read_done(self):
        try: return json.loads((self.work / 'done.json').read_text('utf8'))
        except (OSError, ValueError): return {}
    def is_done(self, name, key, out):                                 # out: the files that came of it, {name: [size, crc]}
        d = self.done.get(name)
        if not d or d['key'] != key: return False
        try: return all((self.work / n).stat().st_size == v[0] and crc(self.work / n) == v[1] for n, v in d['out'].items())
        except OSError: return False
    def set_done(self, name, key, files): self.done[name] = dict(key=key, out={p.relative_to(self.work).as_posix(): [p.stat().st_size, crc(p)] for p in files}); write(self.work / 'done.json', json.dumps(self.done).encode())
    def rpcs3_words(self, e):
        return {'start': _('RPCS3 does not start on this device: {w}', w=e.what), 'slow': _('RPCS3 did not answer. Press INSTALL again. If it happens once more: delete the RPCS3 file and get it anew.'), 'window': _('This RPCS3 is too old: it cannot install the PS3 system software by itself. Press "Get what is missing" for a newer one, or get it from rpcs3.net.'), 'system': _('RPCS3 could not install the PS3 system software. Is PS3UPDAT.PUP complete? Get it again.'),
            'decrypt': _('RPCS3 could not decrypt {w}. Is your copy of the disc complete?', w=e.what), 'package': _('RPCS3 could not unpack {w}. Get it again, or take it out of the folder: then the game is installed without it.', w=e.what) if e.what in getattr(self.g, 'EXTRA', dict(packages={}))['packages'].values() else _('RPCS3 could not install package {w} of the update. Get the package again.', w=e.what), 'unpack': _('"{w}" could not be unpacked. Get RPCS3 again.', w=e.what)}[e.why]
    def make_rpcs3(self, need_system, need):
        self.rp = None; self.flash = None
        if not need: return
        self.rp = rpcs3.Rpcs3(self.parts['rpcs3'].at, self.work / 'rpcs3', self.lib(), self.stop, self.log); self.tell(.05, _('Unpacking RPCS3')); self.rp.open(); s = self.parts.get('system')
        if need_system and s:
            if s.pup: self.tell(.4, _('RPCS3 installs the PS3 system software')); self.flash = self.rp.install_system(s.at)
            else: self.flash = s.at
            self.log(f'system software {rpcs3.system_of(self.flash)}')
    def lib(self):                                                     # what RPCS3 wants and a small Linux lacks: an empty library of that name is enough, nothing is drawn
        import ctypes
        try: ctypes.CDLL('libOpenGL.so.0'); return None
        except OSError: return self.bin / 'lib/empty'
    def make_update(self, upd, have):
        self.update_from = None
        if not upd: return
        if have and not self.parts.get('update'): self.update_from = self.to / 'data/game/update'; return
        if have: self.update_from = self.to / 'data/game/update'; return
        u = self.parts['update']
        if u.folder: self.update_from = u.at; return
        at = self.work / 'update'; key = ' '.join(k.sum for k in u.packages)
        if self.is_done('update', key, None): self.update_from = at; return
        n = len(u.packages); all_ = sum(k.bytes for k in u.packages); done = 0
        for k in u.packages:
            def step(b): nonlocal done; done += b; self.tell(.05 * done / all_, _('Checking the packages'))
            if not k.right(step): raise No(_('Package {v} is damaged: what is in it does not match its own checksum. Get it again.', v=ps3.short(k.version)))
        got = self.rp.install_packages(u.packages, lambda s, v: self.tell(.05 + .93 * s, _('Package {v}', v=ps3.short(v)))); shutil.rmtree(at, ignore_errors=True); os.rename(got, at); self.set_done('update', key, below(at)); self.update_from = at
    def make_exe(self, old):
        for s in ('tools',): shutil.rmtree(self.work / s, ignore_errors=True)
        for d in ('ppu', 'scan', 'spu'): shutil.copytree(self.bin / 'tools' / d, self.work / 'tools' / d, ignore=shutil.ignore_patterns('__pycache__'))
        self.other = False; E = self.g.encrypted(self.version)
        for i, x in enumerate(E):
            (where, name), a, b, to, sha, kind = x; out = self.work / to; self.tell(i / len(E))
            if out.is_file() and hashlib.sha1(out.read_bytes()).hexdigest() == sha: continue
            if old or (self.old_part('data/' + to) and self.old_right(x)): data = (self.to / 'data' / to).read_bytes()
            elif kind == 'data': p = (self.parts.get('open') or {}).get(sha); data = Path(p).read_bytes() if p else self.source(where, name)       # a file of the system software that is not encrypted (the console's MP3 decoder)
            else:
                p = (self.parts.get('open') or {}).get(sha); data = Path(p).read_bytes() if p else self.source(where, name); how, t = opened.ready(self.g, x, data)
                if how in (opened.YES, opened.OTHER): data = t; self.log(f'{b}: unlocked already')
                elif how == opened.CHANGED: raise No(_('{f} here is unlocked already, but it was changed (patched), or it belongs to another version.', f=a))
                elif self.rp is None: raise No(_('{w} could not be read.', w=a))      # it was there when the page was made
                else: data = self.rp.decrypt(data, a, b, self.handed(to))
            if kind == 'library':
                k, data = ps3.library(data, sha)
                if k is None: raise No(_('RPCS3 could not decrypt {w}. Is your copy of the disc complete?', w=a))
                if k == 'other': self.other = True; self.log(f'WARNING: {a} is not the tested one: it is from another version of the system software, or it was changed')
            elif hashlib.sha1(data).hexdigest() != sha: raise No(_('{w} is not what this port was made from. Check that your copy of the disc and of the update are as they were made.', w=b))
            write(out, data)
    def handed(self, to):
        """What a program is opened with that another one starts (game.py, STARTED_BY): the 16 bytes that the starter hands to the console's system, as RPCS3 asks for them. Out of the player's own file, for this one start of RPCS3; never shown, logged or written"""
        s = getattr(self.g, 'STARTED_BY', {}).get(to)
        if not s: return None
        (where, name), a, b, place = s; d = self.source(where, name); d = opened.unwrap(d) or self.rp.decrypt(d, a, b); big = lambda at, n: int.from_bytes(d[at:at + n], 'big')
        if d[:6] == b'\x7fELF\2\2':
            for i in range(big(56, 2)):
                h = big(32, 8) + i * big(54, 2); at, va, n = big(h + 8, 8), big(h + 16, 8), big(h + 32, 8)
                if big(h, 4) == 1 and va <= place and place + 16 <= va + n and at + place - va + 16 <= len(d): return d[at + place - va:][:16].hex().encode() + b'\n'
        raise No(_('{w} is not what this port was made from. Check that your copy of the disc and of the update are as they were made.', w=a))
    def source(self, where, name):
        if where == 'extra': return self.kept().read_bytes()
        if where == 'update': return (self.update_from / name).read_bytes()
        if where == 'system': return (self.flash / name).read_bytes()
        if (l := self.parts.get('game')):
            with self.open_disc(l) as d: return d.read(opened.place(self.g, d, name), 1 << 30)
        with ps3.Folder(self.to / 'data/game/disc') as d:
            q = opened.place(self.g, d, name)
            if not q: raise FileNotFoundError(2, 'not there', name)
            return d.read(q, 1 << 30)
    def open_disc(self, l): d = ps3.Iso(l.at) if l.image else ps3.Folder(l.at); d.name_rightly(getattr(self.g, 'DISC_NAMES', ())); return d
    def translate(self):
        w = self.work; key = self.recipe()
        if self.is_done('translate', key, None): return
        shutil.rmtree(w / 'generated', ignore_errors=True); shutil.rmtree(w / 'code', ignore_errors=True); (w / 'generated').mkdir(); R = self.g.rounds(self.version); py = sys.executable; begun = time.time(); over = [False]
        def one(c):
            c = [{'{ppu}': self.bin / 'tools/ppu/ppu', '{py}': py}.get(x, x) for x in c]; code, said = child.run(c, w, self.stop, dict(os.environ, PYTHONHOME=os.environ.get('PYTHONHOME', '')) if os.environ.get('PYTHONHOME') else None)
            if code: self.log(said[-1500:]); raise No(_('Translating the game did not work: {w}', w=(said.strip().splitlines() or ['?'])[-1][-300:]))
        def clock():
            while not over[0]:
                try: self.tell(min(.97, (time.time() - begun) / (self.plan['translate'] * self.speed)))
                except Stopped: return
                time.sleep(.3)
        t = threading.Thread(target=clock, daemon=True); t.start()
        try:
            for r in R:
                with ThreadPoolExecutor(len(r)) as ex: list(ex.map(one, r))
        finally: over[0] = True; t.join()
        self.set_done('translate', key, below(w / 'generated') + below(w / 'exe'))
    def compile(self):
        """Every compiler runs in the working folder with short names, so that no folder of this device stands in what is made, and a second compiling gives the same bytes. An object that is there and was made of the same text stays"""
        g, w, b = self.g, self.work, self.bin; shutil.rmtree(w / 'code', ignore_errors=True); shutil.copytree(b / 'code', w / 'code'); shutil.rmtree(w / 'include', ignore_errors=True); shutil.copytree(b / 'include', w / 'include'); O = w / 'objects'; O.mkdir(exist_ok=True); llvm = (b / 'llvm').resolve(); profile = g.PROFILE(self.version); use = []
        if profile and (b / profile).is_file(): shutil.copyfile(b / profile, w / profile); use = ['-fsplit-machine-functions', f'-fprofile-use={profile}', '-Wno-everything']
        env = dict(PATH='/usr/bin:/bin', LC_ALL='C', LD_LIBRARY_PATH=str(llvm / 'lib'), TMPDIR=str(O)); inc = [x for i in g.INCLUDES for x in (['-isystem', str(llvm / 'lib/clang/20/include')] if i == '{clang}' else [f'-I{i}'])]; base = [llvm / 'bin/clang', '--driver-mode=g++', *g.FLAGS, *use, *inc]
        W = [(f, name, more) for name, what, more in g.GROUPS for f in sorted(w.glob(what))]
        if len(W) < g.LEAST_FILES: raise No(_('Translating the game did not work: {w}', w=f'{len(W)} files'))
        sum_ = {f: crc(f) for f, _n, _m in W}; head = zlib.crc32(repr(([str(x) for x in g.FLAGS], bool(use), self.recipe())).encode()); book = O / 'made.txt'; made = {}
        try: made = {l.split()[0]: l.split()[1:] for l in book.read_text().splitlines() if len(l.split()) == 4}
        except OSError: pass
        cost = {f: f.stat().st_size + 20000 for f, _n, _m in W}; all_ = sum(cost.values()); done = 0; lock = threading.Lock(); bad = []; count = 0; kept = 0; again = [0]
        def one(x):
            nonlocal done, count, kept; f, name, more = x; o = O / f'{name}_{f.stem}.o'; key = f'{sum_[f]:08x}{head:08x}'
            if bad or self.stop(): return None
            m = made.get(o.name)
            if m and m[0] == key and o.is_file() and o.stat().st_size == int(m[1]) and f'{crc(o):08x}' == m[2]:
                with lock: done += cost[f]; count += 1; kept += cost[f]; again[0] += 1
                return o
            try: code, said = child.run([*base, *more, '-c', f.relative_to(w).as_posix(), '-o', o.relative_to(w).as_posix()], w, self.stop, env, every=.3)
            except child.Ended: return None
            except OSError as e: bad.append(str(e)); return None
            if code or not o.is_file(): bad.append(f'{f.name}: ' + (said.strip()[-900:] or f'the compiler ended with {code}')); return None
            with lock:
                done += cost[f]; count += 1
                with open(book, 'a') as t: t.write(f'{o.name} {key} {o.stat().st_size} {crc(o):08x}\n')
            return o
        W.sort(key=lambda x: -cost[x[0]]); over = [False]; n = self.jobs or jobs_now(); t0 = time.time()
        def clock():
            while not over[0]:
                s = done / all_; part = (done - kept) / max(1, all_ - kept); self.begun = t0 + 0
                try: self.share_of(s, part, t0, count, len(W))
                except Stopped: return
                time.sleep(.3)
        t = threading.Thread(target=clock, daemon=True); t.start()
        try:
            with ThreadPoolExecutor(n) as ex: objects = list(ex.map(one, W))
        finally: over[0] = True; t.join()
        if self.stop(): raise Stopped
        self.log(f'{len(W)} files, {again[0]} of them were compiled already')
        if bad:
            self.log(bad[0])
            raise No(_('This device has too little memory for the compiler. Close other programs and press INSTALL again: it goes on where it was.') if re.search(r'out of memory|bad_alloc|ended with -9', bad[0]) else _('Compiling the game did not work: {w}', w=bad[0][-300:]))
        write(O / 'objects.txt', '\n'.join(f'"objects/{o.name}"' for o in sorted(objects)).encode()); so = w / g.CODE
        code, said = child.run([llvm / 'bin/lld', '-flavor', 'gnu', *g.LINK, '-o', g.CODE + '~', '@objects/objects.txt'], w, self.stop, env)
        if code: self.log(said[-1500:]); raise No(_('Compiling the game did not work: {w}', w=said.strip()[-300:]))
        self.check_code((w / (g.CODE + '~')).read_bytes()); os.replace(w / (g.CODE + '~'), so)
    def share_of(self, s, part, t0, count, n):
        real = time.time() - t0; left = real * (1 - part) / part if part > .03 and real > 5 else None; names = list(self.plan); k = names.index('compile'); done = sum(self.plan[x] for x in names[:k]) + self.plan['compile'] * s
        if left is not None: left += self.speed * sum(self.plan[x] for x in names[k + 1:])
        if self.stop(): raise Stopped
        self._tell('compile', done / (sum(self.plan.values()) or 1), _('{a} of {b}', a=count, b=n), left)
    def check_code(self, b):
        g = self.g; at = struct.unpack_from('<Q', b, 40)[0] if b[:5] == b'\x7fELF\2' else 0
        if len(b) < g.LEAST_BYTES or not at or g.MARK not in b: raise No(_('Compiling the game did not work: {w}', w=f'{len(b)} bytes'))
        z, n, k = struct.unpack_from('<HHH', b, 58); s = struct.unpack_from('<Q', b, at + z * k + 24)[0]; names = {b[(i := s + struct.unpack_from('<I', b, at + z * j)[0]):b.index(b'\0', i)] for j in range(n)}
        if names & {b'.init_array', b'.ctors'}: raise No(_('Compiling the game did not work: {w}', w='.init_array'))
    # ---- the disc and the update into the installation. They are the same in every version of ours, so they go to their places at once, each under another name until it is whole
    def make_disc(self):
        self.L = {}; T = []; old = self.had.get('files', {}); u = self.update_from; l = self.parts.get('game'); disc = None
        if self.have_disc(): T += [(None, n, v) for n, v in old.items() if n.startswith('data/game/disc/')]
        else:
            d = disc = self.open_disc(l); names = [n for n in d.files if not n.startswith('PS3_UPDATE/')]
            # DISC_NEEDED: the files the game cannot do without, named. A game without this list is judged by the number of files, and copying tools add files of their own to some copies
            need = getattr(self.g, 'DISC_NEEDED', ()); gone = ps3.lacking(d, self.g)
            if gone: raise No(_('The copy is damaged or not complete: {f} has another size than on the disc.', f=gone[0]) if gone[1] else _('The copy is damaged or not complete: {f} is missing.', f=gone[0]))
            if not need and len(names) < self.g.DISC_FILES: raise No(_('Your copy of the disc is not complete: it has {a} of {b} files.', a=len(names), b=self.g.DISC_FILES))
            T += [((d, n), 'data/game/disc/' + n, [d.bytes(n)]) for n in names]
        if u: T += [((None, u / p.relative_to(u)) if u != self.to / 'data/game/update' else None, 'data/game/update/' + p.relative_to(u).as_posix(), [p.stat().st_size]) for p in below(u)]
        note = self.work / 'copied.txt'; seen = {}
        if note.is_file():
            for line in note.read_text('utf8', 'replace').splitlines():
                x = line.split(' ', 3)
                if len(x) == 4: seen[x[3]] = [int(x[0]), int(x[1]), int(x[2])]
        all_ = sum(v[0] for _s, _n, v in T) or 1; done = 0; bad = []
        def step(k): nonlocal done; done += k; self.tell(done / all_, _('{a} of {b}', a=size(done), b=size(all_)))
        with open(note, 'a', encoding='utf8') as f:
            for src, n, v in T:
                t = self.to / n
                if src is None: self.L[n] = old.get(n) or [v[0], crc(t), t.stat().st_mtime_ns]; step(v[0]); continue
                s = t.stat() if t.is_file() and not t.is_symlink() else None; k = seen.get(n) or (old.get(n) if len(old.get(n, [])) > 2 else None)
                if n not in self.bad and s and s.st_size == v[0] and k and k[0] == v[0] and (k[2] == s.st_mtime_ns or self.repair and n in old and old[n][0] == v[0]): self.L[n] = k; step(v[0]); continue
                t.parent.mkdir(parents=True, exist_ok=True); part = t.with_name(t.name + '~part'); part.unlink(missing_ok=True); d, name = src; own = name if d is None else d.at(name) if isinstance(d, ps3.Folder) else None
                if own is not None and self.second_name(own, part): c = crc(part, None, step)      # a second name for the same file: no second copy
                else:
                    c = 0
                    with open(part, 'wb') as o:
                        if own is not None: c = crc(own, o, step)
                        else:
                            for b in d.blocks(name): c = zlib.crc32(b, c); o.write(b); step(len(b))
                if part.stat().st_size != v[0]: part.unlink(); raise No(_('Your copy of the game cannot be read to the end. Is the drive still connected?'))
                if n in self.bad and n in old and [v[0], c] != old[n][:2]: part.unlink(); raise No(_('Your own copy of the game is damaged too: {f}. Another copy of your disc is needed.', f=n.rpartition('/')[2]))
                os.replace(part, t); s = t.stat(); self.L[n] = [v[0], c, s.st_mtime_ns]; f.write(f'{v[0]} {c} {s.st_mtime_ns} {n}\n')
        disc and disc.close()
    def second_name(self, a, b):
        try: os.link(a, b); return True
        except OSError: return False
    # ---- the rest: everything of ours and what was made, in one short moment
    def ours(self):                                                    # (file, its place), what the port itself lays into the folder
        base = self.bin / 'files'
        for p in below(base): yield p, p.relative_to(base).as_posix()
    def finish(self, code_old, made_old):
        w, g, new = self.work, self.g, self.work / 'new'; shutil.rmtree(new, ignore_errors=True); L = self.L; put = []
        def lay(p, n, second=False):
            t = new / n; t.parent.mkdir(parents=True, exist_ok=True); second and self.second_name(p, t) or shutil.copyfile(p, t); L[n] = [t.stat().st_size, crc(t)]; os.access(p, os.X_OK) and p.suffix != '.txt' and not second and t.chmod(0o755); put.append(n)
        for p, n in self.ours(): lay(p, n); self.tell(.1)
        for d in g.KEEP:
            for p in below(w / d): lay(p, f'data/{p.relative_to(w).as_posix()}')
        if made_old: L.update({n: v for n, v in self.had['files'].items() if n.startswith('data/exe/') and n not in L})      # nothing was translated anew: all of it stays
        if code_old: L[g.CODE] = self.had['files'][g.CODE]
        else: lay(w / g.CODE, g.CODE, True)
        for n in ('start.sh', g.PROGRAM): (new / n).chmod(0o755)
        if self.bin.resolve() != (self.to / 'setup').resolve():         # the setup itself, for Repair and for going on. A real copy: the next download may be unpacked over this one
            for p in below(self.bin):
                r = p.relative_to(self.bin).as_posix()
                if '__pycache__' in p.parts or r == 'place.txt': continue
                t = new / 'setup' / r; t.parent.mkdir(parents=True, exist_ok=True); shutil.copy2(p, t); L[f'setup/{r}'] = [t.stat().st_size, crc(t)]; put.append(f'setup/{r}'); self.tell(.4)
            for p in sorted(self.bin.rglob('*')):
                if p.is_symlink(): t = new / 'setup' / p.relative_to(self.bin); t.parent.mkdir(parents=True, exist_ok=True); os.symlink(os.readlink(p), t)
        else: L.update({n: v for n, v in self.had.get('files', {}).items() if n.startswith('setup/')})
        self.extra and self.extra(new, L, put); self.tell(.7); last = (g.PROGRAM, g.CODE); had = self.had.get('files', {})
        for n, v in had.items():
            if n.startswith('from_pc/') and (self.to / n).is_file(): L[n] = v
        d = dict(version=g.VERSION, program=g.PROGRAM, game=self.version, recipe=self.recipe(), system='other' if self.other else 'tested', made=time.strftime('%Y-%m-%d %H:%M'), files=L)
        plan = dict(list=d, put=[x for x in put if x not in last] + [x for x in last if x in put], links={q.relative_to(new).as_posix(): os.readlink(q) for q in new.rglob('*') if q.is_symlink()}, gone=[n for n in had if n not in L and '..' not in n.split('/') and not n.startswith(('/', 'player/', 'from_pc/', NEW))])
        os.sync(); self.tell(.9); write(self.work / MOVING, json.dumps(plan).encode()); finish_moving(self.to, g, True); self.clear()
    def clear(self):                                                   # the working folder; a file of the player's is in it only by a second name
        for p in sorted(self.work.iterdir()):
            if p.name not in (whose.MARK, whose.BUSY): shutil.rmtree(p, ignore_errors=True) if p.is_dir() and not p.is_symlink() else p.unlink()
    def make_shaders(self):
        """The programs for the graphics chip are made now, else the first matches would stutter. Without them the game works too: nothing here may fail the installation"""
        user = self.to / 'player'; user.mkdir(exist_ok=True); f = user / 'shaders.txt'; f.unlink(missing_ok=True); env = dict(os.environ, TMX_BUILD_SHADERS='1', TMX_SHADER_PROGRESS=str(f), TMX_LOG=str(user / 'shaders_log.txt')); env.pop('LD_LIBRARY_PATH', None)
        import tempfile
        said = tempfile.TemporaryFile(); p = subprocess.Popen([self.to / 'start.sh', '--shaders'], cwd=self.to, env=env, stdin=subprocess.DEVNULL, stdout=said, stderr=subprocess.STDOUT, start_new_session=True)
        try:
            while p.poll() is None:
                try: d, n, _l = map(int, f.read_text().split())
                except (OSError, ValueError): d, n = 0, 0
                self.tell(d / n if n else 0, _('{a} of {b}', a=d, b=n) if n else ''); time.sleep(.3)
        except Stopped: self.log('shaders: stopped, the game makes the rest while it is played')
        finally:
            if p.poll() is None: child.kill(p)
            f.unlink(missing_ok=True)
        said.seek(max(0, said.seek(0, 2) - 600)); self.log(f'shaders: ended with {p.returncode}' + ('' if not p.returncode else ': ' + said.read().decode('utf8', 'replace').strip()[-500:]))
def wrong(to, step=lambda share: None, stop=lambda: False):            # Repair: names of files that are missing or changed; reads everything
    L = listed(to).get('files', {}); all_ = sum(v[0] for v in L.values()) or 1; done = 0; r = []
    for n, v in L.items():
        if stop(): raise Stopped
        p = Path(to) / n
        try: bad = p.stat().st_size != v[0] or crc(p) != v[1]
        except OSError: bad = True
        done += v[0]; step(done / all_)
        if bad: r.append(n)
    return r
