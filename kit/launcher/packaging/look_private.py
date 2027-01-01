"""Does anything in a release tell who made it?   python look_private.py FOLDER_OR_FILE ... [--also FOLDER_OF_THE_BUILDER] [--no-pictures]
Looked for: the name of the user, of the PC and of git's user, mail addresses, folders of this PC. Where: in every file, as plain and as Windows' wide letters; in the text and the properties of a PDF;
in the properties of pictures, and in what can be read in them (Windows' own text recognition; every page of a PDF is made into a picture first). The names are asked from this PC, none stands here.
Other people's files (Python, LLVM, licences, the list of controllers) name their own authors: there only the folders of this PC and its name count. Ends with 1 when something is found."""
import json, os, re, subprocess, sys, tempfile, zlib
from pathlib import Path
HERE = Path(__file__).resolve().parent; OTHERS = ('bin/tools/python/', 'bin/tools/llvm/', 'bin/licenses/', 'bin/gamecontrollerdb.txt', 'bin/libshaderc_shared.dll')
MAIL = re.compile(rb'(?<![\w.+-])[A-Za-z0-9][\w.+-]{0,40}@(?:[A-Za-z0-9-]{2,30}\.){1,3}[A-Za-z]{2,10}(?![\w-])'); PLACE = re.compile(r'\b[A-Z]:[\\/](?!Games\b|Program Files\b|Windows\b|Users[\\/]You\b)[\w .()\\/-]{3,80}')
def git(what):
    try: return subprocess.run(['git', 'config', '--global', what], capture_output=True, text=True).stdout.strip()
    except OSError: return ''
def names():                                                          # words that belong to this person and this PC
    v = {os.environ.get(n, '') for n in ('USERNAME', 'COMPUTERNAME', 'USERDOMAIN')} | {Path(os.path.expanduser('~')).name, git('user.name'), git('user.email'), git('user.email').partition('@')[0]}; return {x for x in v if len(x) > 2 and x.lower() not in ('user', 'admin', 'workgroup', 'desktop')}
def places(also): return {s for a in {os.path.expanduser('~'), os.environ.get('TEMP', ''), *also} if len(a) > 3 for p in (a, str(Path(a).absolute())) for s in (p.replace('/', '\\').rstrip('\\'), p.replace('\\', '/').rstrip('/'), *(['/mnt/' + p[0].lower() + p[2:].replace('\\', '/').rstrip('/')] if p[1:2] == ':' else []))}
# ---- the text of a PDF as Edge writes them: the streams are packed with zlib, and each font says which letter a number is
def pdf_text(b):
    out, maps = [], {}; objects = {int(m[1]): m[2] for m in re.finditer(rb'(?s)(?<!\d)(\d+) 0 obj\b(.*?)\bendobj', b)}
    def stream(o):
        m = re.search(rb'(?s)stream\r?\n(.*?)\r?\nendstream', o); d = m[1] if m else b''
        if b'FlateDecode' in o[:m.start() if m else 0]:
            try: d = zlib.decompressobj().decompress(d)
            except zlib.error: d = b''
        return d
    wide = lambda h: bytes.fromhex(h.decode()).decode('utf-16-be', 'replace')
    for n, o in objects.items():
        if m := re.search(rb'/ToUnicode (\d+) 0 R', o):
            t = stream(objects.get(int(m[1]), b'')); d = maps.setdefault(n, {})
            for block in re.findall(rb'(?s)beginbfchar(.*?)endbfchar', t): d.update({int(a, 16): wide(x) for a, x in re.findall(rb'<([0-9A-Fa-f]+)>\s*<([0-9A-Fa-f]+)>', block)})
            for block in re.findall(rb'(?s)beginbfrange(.*?)endbfrange', t):
                for a, z, x in re.findall(rb'<([0-9A-Fa-f]+)>\s*<([0-9A-Fa-f]+)>\s*<([0-9A-Fa-f]+)>', block):
                    for i in range(int(z, 16) - int(a, 16) + 1): d[int(a, 16) + i] = wide(x[:-4] + b'%04X' % (int(x[-4:], 16) + i))
    fonts = {m[1]: int(m[2]) for o in objects.values() for f in re.findall(rb'(?s)/Font\s*<<(.*?)>>', o) for m in re.finditer(rb'/(\w+) (\d+) 0 R', f)}
    for o in objects.values():
        t = stream(o)
        if b' Tf' not in t: continue
        now = {}
        for m in re.finditer(rb'(?s)/(\w+) [\d.]+ Tf|<([0-9A-Fa-f]+)>|\((?:\\.|[^\\)])*\)|\bET\b', t):
            if m[1]: now = maps.get(fonts.get(m[1]), {})
            elif m[2]: h = m[2]; out.append(''.join(now.get(int(h[i:i + 4], 16), '') for i in range(0, len(h), 4)))
            elif m[0] == b'ET': out.append(' ')
            else: s = re.sub(rb'\\([0-7]{1,3})|\\(.)', lambda k: bytes([int(k[1], 8)]) if k[1] else {b'n': b'\n', b'r': b'\r', b't': b'\t', b'b': b'\b', b'f': b'\f'}.get(k[2], k[2]), m[0][1:-1]); out.append(''.join(now.get(int.from_bytes(s[i:i + 2], 'big'), '') for i in range(0, len(s), 2)) if now else s.decode('latin-1'))
    return ''.join(out)
def pdf_says(b): return {k.decode(): v for k in (b'Author', b'Creator', b'Producer', b'Title', b'Subject', b'Keywords', b'CreationDate', b'ModDate') for v in [re.search(rb'/' + k + rb'\s*\(((?:\\.|[^\\)])*)\)', b)] if v for v in [v[1].decode('latin-1')]}
def read_pictures(files):
    if not files: return {}
    with tempfile.TemporaryDirectory() as t:
        n, o = Path(t) / 'names.txt', Path(t) / 'out.json'; n.write_text('\n'.join(map(str, files)), 'utf8'); r = subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', str(HERE / 'guide/windows_pdf.ps1'), '-Read', str(n), '-Out', str(o)], capture_output=True, text=True)
        if r.returncode or not o.exists(): sys.exit('the pictures could not be read: ' + r.stderr[-400:])
        return {k: v or '' for k, v in json.loads(o.read_text('utf8')).items()}
def pages(also, more=()): return {m[1].lower() for a in also for f in [Path(a) / 'game.txt'] if f.is_file() for m in [re.search(r'(?m)^page = ([\w.-]+/[\w.-]+)', f.read_text('utf8'))] if m} | {x.lower() for x in more}      # the public page of the port, which "Check for updates" has to ask: exactly this address may stand in the program, with the name in it; the name alone or anywhere else may not
def makers(also, who): return {m.lower() for a in also for f in [Path(a) / 'launcher/look/title_licence.txt'] if f.is_file() for m in MAIL.findall(f.read_bytes()) if not any(x.lower().encode() in m.lower() for x in who)}      # the maker of the game's free lettering: the address stands in its licence, which has to go along, and in the font. Never one that belongs to the person here
def look(paths, also, pictures=True, person=None, more=()):
    known = pages(also, more); who = person if person is not None else names(); where = places(also); fonts = makers(also, who); found, seen, read, temp = [], 0, [], tempfile.TemporaryDirectory()
    def text(at, s, strict=True):                                     # words of a person, as words: "Ann" in "Annex" does not count
        low = s.lower()
        for x in known: low = re.sub(r'(?<![\w.-])' + re.escape(x) + r'(?![\w.-])', ' ', low)
        for x in who:
            if strict and re.search(r'(?<![^\W_])' + re.escape(x.lower()) + r'(?![^\W_])', low): found.append(f'{at}: the name "{x}"')
        for x in where:
            if x.lower() in low: found.append(f'{at}: a folder of this PC, {x}')
        if strict: found.extend(f'{at}: a mail address, {m.decode()}' for m in set(MAIL.findall(s.encode('utf8', 'ignore'))) if m.lower() not in fonts)
    files = [(f, f.relative_to(p).as_posix()) if p.is_dir() else (f, f.name) for p in map(Path, paths) for f in (sorted(p.rglob('*')) if p.is_dir() else [p]) if f.is_file()]
    for f, n in files:
        b = f.read_bytes(); seen += 1; other = n.startswith(OTHERS); own = not other
        if re.search('|'.join(re.escape(x) for x in who) or '$^', n, re.I): found.append(f'{n}: a name in the name of the file')
        for s in (b.decode('latin-1'), b[:len(b) & ~1].decode('utf-16-le', 'ignore'), b[1:1 + (len(b) - 1 & ~1)].decode('utf-16-le', 'ignore') if b[:2] == b'MZ' else ''): text(n, s, own and f.suffix.lower() not in ('.exe', '.dll', '.pdf', '.png', '.jpg'))
        if own and f.suffix.lower() in ('.exe', '.dll'):               # a program: only whole words that stand there as text
            for t in re.findall(rb'[\x20-\x7e]{6,}', b) + [x[::2] for x in re.findall(rb'(?:[\x20-\x7e]\0){6,}', b)]:
                if not any(x.lower().encode() in t.lower() for x in who) and b'@' not in t: continue
                text(n, re.sub(r'@(?![a-z][a-z0-9-]+\.(?:[a-z]+\.)?(?:com|net|org|edu|gov|io|dev|me|co|uk|de|fr|es|it|nl|be|ch|at|eu|ca|jp|ru|pl|se|no|fi|dk)\b)', ' ', t.decode('latin-1')))      # pictures inside it are full of @
        if f.suffix.lower() == '.pdf':
            text(n + ', its text', pdf_text(b)); says = pdf_says(b); text(n + ', its properties', ' '.join(says.values()))
            if says.get('Author'): found.append(f'{n}: an author is named: {says["Author"]}')
            if not re.search(r'\w{4}', pdf_text(b)): found.append(f'{n}: its text could not be read, so nobody has looked at it')
            found.extend(f'{n}: a folder, {x}' for x in set(PLACE.findall(pdf_text(b))))
            if pictures:
                d = Path(temp.name) / str(seen); r = subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', str(HERE / 'guide/windows_pdf.ps1'), '-Pdf', str(f.resolve()), '-Out', str(d), '-Width', '2400'], capture_output=True, text=True)
                if r.returncode: found.append(f'{n}: its pages could not be drawn: {r.stderr[-200:]}')
                read += [(p, f'{n}, {p.stem}') for p in sorted(d.glob('*.png'))]
        if f.suffix.lower() in ('.png', '.jpg', '.jpeg', '.gif', '.bmp'):
            if own and re.search(rb'tEXt|iTXt|zTXt|eXIf|Exif\0|http://ns.adobe.com/xap', b): found.append(f'{n}: the picture has properties of its own (who, when, with what)')
            read.append((f.resolve(), n)) if pictures and own else None
    said = read_pictures([p for p, _ in read])
    for p, n in read: s = said.get(str(p), ''); text(n + ', read in the picture', s); found.extend(f'{n}, read in the picture: a folder, {x}' for x in set(PLACE.findall(s)))
    temp.cleanup(); return sorted(set(found)), seen, len(read)
if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8'); a = sys.argv[1:]; also = [a.pop(i + 1) for i in [k for k, x in enumerate(a) if x == '--also'][::-1]]; more = [a.pop(i + 1) for i in [k for k, x in enumerate(a) if x == '--page'][::-1]]; pictures = '--no-pictures' not in a; a = [x for x in a if not x.startswith('--')]
    if not a: sys.exit(__doc__)
    bad, files, pics = look(a, also, pictures, more=more)
    for b in bad: print('TELLS:', b)
    print(f'{files} files and {pics} pictures looked at, {len(bad)} places tell something about the person or the PC'); sys.exit(bool(bad))
