"""The player's own RPCS3 at work: it decrypts, installs the system software and unpacks update packages. This port has no keys.
It runs without a window and without the internet, and everything it writes goes into a folder of ours (HOME and the XDG folders point there), so the player's own RPCS3, with its games and saves, stays as it is.
An AppImage is unpacked first: then it needs no FUSE. Tried with 0.0.38-18509 and 0.0.44-20783; the older one cannot install the system software without a window (NoWindow)."""
import atexit, os, re, shutil, struct, tempfile, time
from pathlib import Path
import child, ps3
NEW_ENOUGH = 20783                                                     # the first build of which we know that it installs the system software without a window
class Failed(Exception):                                               # why: a word for the page (start, slow, window, system, decrypt, package, unpack); said: what RPCS3 said, for the log
    def __init__(self, why, what='', said=''): super().__init__(f'{why} {what}'); self.why, self.what, self.said = why, what, said
def is_appimage(p):
    try:
        with open(p, 'rb') as f: b = f.read(11)
        return b[:4] == b'\x7fELF' and b[8:11] == b'AI\2'
    except OSError: return False
def whole(p):                                                          # an AppImage whose download has come to its end: its file system (squashfs) says how long it is
    with open(p, 'rb') as f:
        h = f.read(64); at = struct.unpack_from('<Q', h, 40)[0] + struct.unpack_from('<HH', h, 58)[0] * struct.unpack_from('<H', h, 60)[0]; size = os.fstat(f.fileno()).st_size
        if at + 96 > size: return False
        f.seek(at); s = f.read(96); return s[:4] != b'hsqs' or at + struct.unpack_from('<Q', s, 40)[0] <= size
def config_of(home=None):                                              # the folders in which the player's RPCS3 may keep its settings
    h = Path(home or os.environ.get('HOME', '/')); x = os.environ.get('XDG_CONFIG_HOME'); r = [Path(x) / 'rpcs3'] if x and not home else []; return r + [h / '.config/rpcs3', h / '.var/app/net.rpcs3.RPCS3/config/rpcs3']
def drive(config, name):                                               # 'dev_hdd0', 'dev_flash': where the player told RPCS3 to keep it (vfs.yml)
    config = Path(config); t = ''
    for f in (config / 'config/vfs.yml', config / 'vfs.yml'):
        try: t = f.read_text('utf8', 'replace'); break
        except OSError: pass
    m = re.search(rf'(?m)^/{name}/:[ \t]*(.*?)[ \t\r]*$', t); v = m[1].strip('"\'') if m else ''; e = re.search(r'(?m)^\$\(EmulatorDir\):[ \t]*(.*?)[ \t\r]*$', t); own = Path(e[1].strip('"\'')) if e and e[1].strip('"\'') else config
    return config / name if not v else own / v.partition('$(EmulatorDir)')[2].lstrip('/') if v.startswith('$(EmulatorDir)') else Path(v)
def game_places(config, title):                                        # where the player's RPCS3 has noted that a game lies
    for f in (Path(config) / 'config/games.yml', Path(config) / 'games.yml'):
        try: t = f.read_text('utf8', 'replace')
        except OSError: continue
        if m := re.search(rf'(?m)^{title}:[ \t]*(.*?)[ \t\r]*$', t): return Path(m[1].strip('"\''))
def system_of(flash):                                                  # version of an installed system software, '' = none. '?' = there, but which?
    flash = Path(flash)
    if not all((flash / f'sys/external/{n}').is_file() for n in ('libsre.sprx', 'libspurs_jq.sprx')): return ''
    try: m = re.search(r'release:0?(\d+\.\d\d)', (flash / 'vsh/etc/version.txt').read_text('latin1')); return m[1] if m else '?'
    except OSError: return '?'
class Rpcs3:
    def __init__(self, program, work, lib=None, stop=lambda: False, log=print):      # lib: a folder with what a small Linux may lack (an empty libOpenGL.so.0)
        self.program, self.work, self.lib, self.stop, self.log = Path(program), Path(work), lib, stop, log; self.own = self.work / 'own'; self.config = self.own / 'rpcs3'; self.exe = None; self.build = 0
    def env(self):
        o, t = self.own, self.own / 'temp'; t.mkdir(parents=True, exist_ok=True); t.chmod(0o700); e = dict(PATH='/usr/local/bin:/usr/bin:/bin', LC_ALL='C.UTF-8', HOME=str(o), XDG_CONFIG_HOME=str(o), XDG_CACHE_HOME=str(o / 'cache'), XDG_DATA_HOME=str(o / 'data'), XDG_RUNTIME_DIR=str(t), TMPDIR=str(t))
        for n in ('http_proxy', 'https_proxy', 'all_proxy'): e[n] = 'http://127.0.0.1:9'      # nobody listens there: whatever it wants from the internet, not now
        if self.lib: e['LD_LIBRARY_PATH'] = str(self.lib)
        if self.exe and self.exe.name == 'AppRun': e['APPDIR'] = str(self.plain())
        return e
    def plain(self):                                                   # a second name without blanks for the unpacked program: the start script inside RPCS3's AppImage breaks at a blank in a folder's name
        if not getattr(self, '_plain', None): d = tempfile.mkdtemp(prefix='port_rpcs3_', dir='/tmp'); self._plain = Path(d) / 'app'; os.symlink(self.exe.parent.resolve(), self._plain); atexit.register(self.no_plain)
        return self._plain
    def no_plain(self):
        p, self._plain = getattr(self, '_plain', None), None
        if p: p.unlink(missing_ok=True); os.rmdir(p.parent)
    def open(self):
        if self.exe: return
        if not is_appimage(self.program): self.exe = self.program; return
        at = self.work / 'program'; mark = at / 'which.txt'; s = self.program.stat(); which = f'{s.st_size} {s.st_mtime_ns}'
        if not (mark.is_file() and mark.read_text() == which):
            shutil.rmtree(at, ignore_errors=True); at.mkdir(parents=True); copy = at / 'rpcs3.AppImage'
            try: os.link(self.program, copy)
            except OSError: shutil.copyfile(self.program, copy)
            if not os.access(copy, os.X_OK): copy.unlink(); shutil.copyfile(self.program, copy); copy.chmod(0o755)      # the player's own file keeps its rights
            code, said = child.run([copy, '--appimage-extract'], at, self.stop, self.env()); copy.unlink(missing_ok=True)
            if code or not (at / 'squashfs-root/AppRun').exists(): raise Failed('unpack', self.program.name, said[-600:])
            mark.write_text(which)
        self.exe = at / 'squashfs-root/AppRun'
    def start(self, *words, folder=None, seconds=90, alive=None, give=None):        # alive(): a number that grows while it works; seconds without a change are too many
        self.open(); last = [time.time(), None]; slow = []
        def stop():
            if self.stop(): return True
            if alive and (n := alive()) != last[1]: last[:] = [time.time(), n]
            if time.time() - last[0] > seconds: slow.append(1); return True
            return False
        try: code, said = child.run([self.exe, *words], folder or self.work, stop, self.env(), give=give)
        except child.Ended:
            if slow: raise Failed('slow', words[0]) from None
            raise ps3.Stopped from None
        except OSError as e: raise Failed('start', str(e)) from e
        if m := re.search(r'\b\d+\.\d+\.\d+-(\d+)-', said): self.build = int(m[1])
        if code in (126, 127) or 'error while loading shared libraries' in said: raise Failed('start', said.strip().splitlines()[-1] if said.strip() else '', said[-900:])
        return code, said
    def version(self):                                                 # build number, 0 = it does not say
        if not self.build: _c, said = self.start('--version', seconds=30); m = re.search(r'\d+\.\d+\.\d+-(\d+)', said); self.build = int(m[1]) if m else 0
        return self.build
    def install_system(self, pup):
        flash = self.config / 'dev_flash'
        if system_of(flash): return flash
        pup = self.near(pup); (self.config / 'log').mkdir(parents=True, exist_ok=True); count = lambda: sum(1 for _ in flash.rglob('*')) if flash.is_dir() else 0
        _code, said = self.start('--headless', '--installfw', pup, seconds=120, alive=count)
        if 'Cannot perform installation in headless mode' in said: raise Failed('window', str(self.build), said[-900:])
        if not system_of(flash): raise Failed('system', '', said[-900:])
        return flash
    def near(self, p):                                                 # a plain name in our own folder, for a file whose path may have any letters
        to = self.work / 'in' / Path(p).name; to.parent.mkdir(parents=True, exist_ok=True); to.unlink(missing_ok=True)
        try: os.link(p, to)
        except OSError: os.symlink(Path(p).resolve(), to)
        return to
    def decrypt(self, data, name, out, give=None):                     # bytes of an encrypted file, its name, the name RPCS3 gives what comes out
        at = self.work / 'in'; at.mkdir(parents=True, exist_ok=True); (at / out).unlink(missing_ok=True); (at / name).write_bytes(data)
        try:
            _code, said = self.start('--decrypt', name, folder=at, give=give)
            if not (at / out).is_file(): raise Failed('decrypt', name, said[-900:])
            return (at / out).read_bytes()
        except Failed as e:
            if give is not None: raise Failed(e.why, e.what) from None   # without its words
            raise
        finally:                                                       # in every way out. What it was told is kept nowhere, so what it noted then is not kept either
            (at / name).unlink(missing_ok=True); (at / out).unlink(missing_ok=True)
            if give is not None:
                for l in [*self.own.rglob('RPCS3.log*'), *self.own.rglob('TTY.log')]: l.unlink(missing_ok=True)
    def install_packages(self, packages, step=lambda share, name: None):
        """RPCS3's own way to install a package asks in a window. But a disc may bring packages along (PS3_GAME/PKGDIR), and RPCS3 installs those by itself before it starts the disc's program.
        So a disc is made up that has nothing but one package; what stands where its program should be is no program, and RPCS3 ends there. Gives the folder of the installed update"""
        g = self.work / 'disc/PS3_GAME'; (g / 'USRDIR').mkdir(parents=True, exist_ok=True); inside = g / 'PKGDIR/PKG00/INSTALL.PKG'; inside.parent.mkdir(parents=True, exist_ok=True); at = self.config / 'dev_hdd0/game' / packages[0].title; shutil.rmtree(at, ignore_errors=True); all_ = sum(k.bytes for k in packages); done = 0
        size = lambda: sum(f.stat().st_size for f in at.rglob('*') if f.is_file()) if at.is_dir() else 0
        for i, k in enumerate(packages, int(time.time()) % 90000):      # a new number each time: RPCS3 installs what a disc brings along only once
            inside.unlink(missing_ok=True)
            try: os.link(k.at, inside)
            except OSError: shutil.copyfile(k.at, inside)
            (self.work / 'disc/PS3_DISC.SFB').write_bytes(b'.SFB' + bytes(0x5FC)); (g / 'USRDIR/EBOOT.BIN').write_text('This is no program. RPCS3 installs what lies in PKGDIR and then finds nothing to run.\n')
            (g / 'PARAM.SFO').write_bytes(ps3.make_sfo([('APP_VER', '01.00'), ('ATTRIBUTE', 0), ('BOOTABLE', 1), ('CATEGORY', 'DG'), ('PARENTAL_LEVEL', 1), ('PS3_SYSTEM_VER', '01.0000'), ('RESOLUTION', 63), ('SOUND_FORMAT', 1), ('TITLE', 'Update'), ('TITLE_ID', f'PORT{i:05}'), ('VERSION', '01.00')])); before = size()
            def alive(): n = size(); step((done + min(k.bytes, max(0, n - before))) / all_, k.version); return n
            _code, said = self.start('--headless', 'disc/PS3_GAME/USRDIR/EBOOT.BIN', alive=alive); s = ps3.sfo((at / 'PARAM.SFO').read_bytes()) if (at / 'PARAM.SFO').is_file() else {}
            if s.get('APP_VER') != k.version if not getattr(k, 'called', '') else size() - before < k.bytes * 9 // 10: raise Failed('package', getattr(k, 'called', '') or ps3.short(k.version), said[-900:])      # called: no update but something for the game (a map pack). What is inside is packed already, so it is about as large as the package
            done += k.bytes; step(done / all_, k.version)
        inside.unlink(missing_ok=True); return at
