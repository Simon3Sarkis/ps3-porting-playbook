"""Looks at a finished release folder with the Python that is packed in it:  RELEASE/bin/tools/python/python.exe -I -B -X utf8 check_release.py RELEASE [FOLDER_OF_THE_BUILDER ...]
Ends with code 1 and says what is wrong when
  - a script of the port wants a module that is not packed, or work cannot be spread over several processes (tools/spu/translate.py does that)
  - a program wants a DLL that is neither in the release nor part of every Windows
  - a header that the translated code is compiled with is not there
  - beside the one program lies anything that a player does not need to see
  - a folder of the person who builds stands in a file, or something of the game
  - a file of a maker of graphics cards is in it, whatever its name: the player gets those from the makers, inside the game. NVIDIA's small library that starts DLSS, linked into the program, is a WARNING: only for a test of your own, never for the public (--public makes it an error)"""
import ast, importlib, re, struct, sys
from pathlib import Path
R = Path(sys.argv[1]).resolve() if __name__ == '__main__' else None; bad = []; public = '--public' in sys.argv
PROGRAM = next((p.name for p in sorted(R.glob('*.exe'), key=lambda p: len(p.name))), 'no program') if R else ''; TITLE = PROGRAM[:-4]; SETTINGS = f'{TITLE} Configuration.exe'      # the names are the game's (game.txt)
WINDOWS = set('kernel32 user32 gdi32 shell32 ole32 oleaut32 advapi32 dwmapi d2d1 dwrite winmm imm32 version setupapi cfgmgr32 ntdll ws2_32 bcrypt winhttp crypt32 msvcrt windowscodecs propsys shlwapi psapi combase uxtheme mswsock iphlpapi rpcrt4 secur32 dbghelp mfplat mfreadwrite mf mfuuid xinput9_1_0 hid dxgi userenv avrt netapi32'.split())

def twice(x): return 2 * x
def imports(path):                                                    # what a script imports when it starts
    for n in ast.parse(path.read_text(encoding='utf8')).body:
        if isinstance(n, ast.Import): yield from (a.name for a in n.names)
        elif isinstance(n, ast.ImportFrom) and not n.level: yield n.module
def dlls(path):                                                       # the import table of a program
    b = path.read_bytes()
    if b[:2] != b'MZ': return
    pe = struct.unpack_from('<I', b, 60)[0]; n, opt = struct.unpack_from('<H', b, pe + 6)[0], struct.unpack_from('<H', b, pe + 20)[0]; s = [struct.unpack_from('<IIII', b, pe + 24 + opt + 40 * i + 8) for i in range(n)]
    def at(rva):
        for size, va, raw, off in s:
            if va <= rva < va + max(size, raw): return off + rva - va
    p = struct.unpack_from('<I', b, pe + 24 + 112 + 8)[0]
    if not p: return
    p = at(p)
    while (name := struct.unpack_from('<I', b, p + 12)[0]): o = at(name); yield b[o:b.index(b'\0', o)].decode().lower(); p += 20

# ---- files of NVIDIA, Intel and AMD: by name, by who signed them, by the company in their version text
MAKERS = {'NVIDIA': rb'nvidia corporation', 'Intel': rb'intel(?:\(r\))? corporation', 'AMD': rb'advanced micro devices'}
NAMES = re.compile(r'^(?:_?nvngx|nvsdk|nvapi|sl\.|(?:lib)?xe(?:ss|ll|fx)|igxess|(?:lib)?(?:amd_)?(?:fidelityfx|ffx)|amdxc|(?:lib)?fsr)[\w.+-]*\.(?:dll|lib|a|exe|bin|so|sys)$', re.I)
def parts(b):                                                         # (the signature, the version text) of a program file, both in small letters; UTF-16 is made plain
    try:
        pe = struct.unpack_from('<I', b, 60)[0]; opt = pe + 24; d = opt + (112 if struct.unpack_from('<H', b, opt)[0] == 0x20B else 96); at, n = struct.unpack_from('<II', b, d + 32); sign = b[at:at + n] if at and at + n <= len(b) else b''
    except struct.error: sign = b''
    said = b''
    for m in re.finditer('VS_VERSION_INFO'.encode('utf-16-le'), b): said += b[m.start():m.start() + 4096]
    return tuple(x.replace(b'\0', b'').lower() for x in (sign, said))
def maker(name, b):                                                    # whose file it is, and how that was seen; None: nobody's of the three
    if NAMES.match(name): return f'by its name {name}'
    if b[:8] == b'!<arch>\n' and (m := re.search(rb'NVSDK_NGX_|xessVK|ffxCreateContext', b)): return f'a library with {m[0].decode()}'
    if b[:2] != b'MZ': return None
    sign, said = parts(b)
    for who, w in MAKERS.items():
        if re.search(w, sign): return f'signed by {who}'
        if re.search(w, said): return f'its version text names {who}'
    if name != PROGRAM and ngx_inside(b): return "NVIDIA's library is linked into it"      # such as the connector that a player's PC makes for itself
def ngx_inside(b): return b'libdev/NGX/' in b or b'failed to load NGXCore' in b      # NVIDIA's library, linked in: words of its own. Names of its functions are no sign, they stand in our own source text too, which the program carries

def main():
    tools = R / 'bin/tools'; scripts = [p for d in ('ppu', 'scan', 'spu') for p in sorted((tools / d).glob('*.py'))]; own = {p.stem for p in scripts}
    if len(scripts) < 7: bad.append(f'only {len(scripts)} scripts are packed')
    for p in scripts:
        for m in imports(p):
            if m in own: continue
            try: importlib.import_module(m)
            except ImportError as e: bad.append(f'{p.relative_to(R)} needs "{m}": {e}')
        for f in re.findall(r"with_name\('([\w.]+)'\)", p.read_text(encoding='utf8')):   # tables beside a script
            if not (p.parent / f).exists(): bad.append(f'{p.relative_to(R)} needs {f}')
    try:
        import concurrent.futures
        with concurrent.futures.ProcessPoolExecutor(4) as x:
            if list(x.map(twice, range(20))) != [2 * i for i in range(20)]: bad.append('processes give wrong answers')
    except Exception as e: bad.append(f'work cannot be spread over processes: {type(e).__name__} {e}')
    if not (tools / 'spu/facts.py').exists() and 'import facts' in (tools / 'spu/translate.py').read_text(encoding='utf8'): bad.append('tools/spu/facts.py is missing')

    loops = re.findall(r'^(?:LOOP|WHOLE|PIECE)\((\w+)', (tools / 'code/split/spu_natives.inc').read_text(encoding='utf8'), re.M); listed = [w[3 + (w[3] in ('function', 'piece'))] for f in sorted((tools / 'game').glob('natives*.txt')) for l in (l.split(';')[0] for l in f.read_text(encoding='utf8').splitlines()) if (w := l.split()) and w[3] != 'entry' and 'closely' not in w[2:4]]; listed = list(dict.fromkeys(listed))      # the list for the program of [extra] too, each name once; those two are for the translator alone
    if loops != listed: bad.append(f'the native loops of the SPU programs do not fit: spu_natives.inc has {loops}, tools/game/natives*.txt {listed}')
    for p in (q for q in R.rglob('*') if q.suffix.lower() in ('.exe', '.dll', '.pyd')):
        for d in dlls(p):
            if not (d.startswith('api-ms-win-') or d.rsplit('.', 1)[0] in WINDOWS or (p.parent / d).exists() or ((tools / 'python') in p.parents and (tools / 'python' / d).exists())): bad.append(f'{p.relative_to(R)} needs {d}, which is not in every Windows and not packed')

    inc = [tools / 'code/split/include', tools / 'llvm/lib/clang/20/include', tools / 'code/include', tools / 'code/split']; seen = set(); todo = [tools / 'code/include/tmx/spu.h', tools / 'code/split/module.cpp']
    ours = {tools / 'code'}                                           # LLVM's own headers name many others behind conditions; ours do not
    while todo:
        p = todo.pop(); seen.add(p)
        if not any(o in p.parents for o in ours): continue
        for n in re.findall(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', p.read_text(encoding='utf8'), re.M):
            f = next((d / n for d in [p.parent] + inc if (d / n).exists()), None)
            if not f: bad.append(f'{p.relative_to(R)} includes {n}, which is not packed')
            elif f not in seen: todo.append(f)

    private = {v for a in sys.argv[2:] if len(a) > 3 and a != '--public' for s in (a.rstrip('\\/').replace('\\', '/'), a.rstrip('\\/').replace('/', '\\')) for v in (s.lower().encode('utf8'), s.lower().encode('utf-16-le'))}
    for p in (q for q in R.rglob('*') if q.is_file()):
        b = p.read_bytes(); low = b.lower()
        if m := maker(p.name, b): bad.append(f'{p.relative_to(R)} is a file of a maker of graphics cards ({m}); the player gets those from the maker')
        if p.name == PROGRAM and ngx_inside(b):
            t = f"{PROGRAM} has NVIDIA's library for DLSS in it (nvsdk_ngx_s.lib)"; bad.append(t + ': not in a public release') if public else print('WARNING:', t + ". Allowed for a test of your own only; a public release must be built without third_party/dlss")
        for v in private:
            if v in low: i = low.index(v); bad.append(f'{p.relative_to(R)} names a folder of the builder: {b[i:i + 120]!r}'); break
        if p.name in (PROGRAM, SETTINGS, 'ppu.exe') and (m := re.search(rb'(?!C:/dvs/p4/build/sw/devrel/libdev/NGX/)[A-Za-z]:[\\/](?:[\w .+()-]+[\\/])+[\w.+-]+\.(?:cpp|h|c|hpp|inc|pdb|obj)', b)): bad.append(f'{p.relative_to(R)} names a source file by its whole path: {m[0]!r}')
        if re.search(r'\.(psarc|sprx|prx|elf|sdat|edat|unedat|self|xvag|bnk|obj|spv|pam|sfo|iso|pkg|pdb)$', p.name, re.I) or p.name in ('EBOOT.BIN', 'tmx_code.dll', 'made.txt', 'settings.ini') or p.name.lower().endswith('.spu.bin') or b[:4] in (b'SCE\0', b'\x7fELF', b'PSAR', b'NPD\0', b'\0PSF'): bad.append(f'{p.relative_to(R)} is not allowed in a release')
    guide = f'{TITLE} - Guide.pdf'; there = {p.name for p in R.iterdir()}; want = {PROGRAM, SETTINGS, guide, 'README.txt', 'recomplauncher.json', 'bin'}
    if not public and guide not in there: print('WARNING: there is no guide yet. Allowed for a test of the person the port is for only'); want.discard(guide)
    if there != want: bad.append(f'a player shall see the game, its settings and the guide: {sorted(there - want)} is too much, {sorted(want - there)} is missing')
    for f in ('libshaderc_shared.dll', 'gamecontrollerdb.txt', 'VERSION', 'licenses/GPL-3.0.txt', 'licenses/GPL-3.0-additional-permission.txt', 'licenses/puff.txt'):
        if not (R / 'bin' / f).exists(): bad.append(f'bin/{f} is missing')
    first = R / 'bin/licenses/READ-ME-FIRST.txt'
    if not first.exists() or 'Mark Adler' not in first.read_text('utf8', 'replace'): bad.append('bin/licenses/READ-ME-FIRST.txt (LICENCES.txt of the game) does not name puff by Mark Adler, of which two functions are in the programs: take the lines from the kit')
    for b in bad: print('NOT RIGHT:', b)
    print(f'{len(scripts)} scripts, {sum(1 for _ in R.rglob("*"))} files and folders looked at, {len(bad)} not right'); return 1 if bad else 0
if __name__ == '__main__': sys.exit(main())
