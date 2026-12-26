"""Packs a finished release folder as RecompLauncher and GitHub want it:  python make_zip.py RELEASE_FOLDER OUT.zip [--test]      (--test: a test version, OUT is called "... test 23.zip")
In the zip lies one folder with the zip's name, and in it, at its top, recomplauncher.json beside the program. Reads the zip again afterwards and ends with code 1 if something is not right
(a file is missing or differs, something lies there that belongs to one player or to the game). Writes the zip's SHA-256 beside it. Deletes nothing: OUT.zip must not be there."""
import hashlib, json, re, sys, zipfile
from pathlib import Path
NEVER = re.compile(r'(^|/)(recompdata|data|user|generated|build|exe)/|(^|/)(tmx_code\.dll|settings\.ini|setup\.ini|portable\.txt|EBOOT\.\w+)$|\.(psarc|sdat|sprx|prx|self|pkg|iso|log|pdb|spv|pyc)$', re.I)
def look(z, top, files, test=False):
    bad = []; there = {i.filename: i for i in z.infolist()}
    if n := z.testzip(): bad.append(f'damaged in the zip: {n}')
    if x := [n for n in there if '\\' in n or not n.startswith(top + '/') or '/../' in n]: bad.append(f'not in the folder {top}: {x[:3]}')
    if set(there) != {f'{top}/{r}' for r in files}: bad.append('the zip and the folder do not hold the same files')
    else: bad += [f'differs: {r}' for r, p in files.items() if hashlib.sha256(z.read(f'{top}/{r}')).digest() != hashlib.sha256(p.read_bytes()).digest()]
    bad += [f'does not belong into a release: {n}' for n in there if NEVER.search(n[len(top) + 1:]) and '/python/' not in n]
    for need in ('recomplauncher.json', 'README.txt', 'bin/VERSION'):
        if f'{top}/{need}' not in there: bad.append(f'missing at the top: {need}')
    if not bad:
        m = json.loads(z.read(f'{top}/recomplauncher.json')); bad += [f'the manifest starts {p}, which is not there' for part in ('start', 'prepare') for p in m[part]['program'] if f'{top}/{p}' not in there]; v = z.read(f'{top}/bin/VERSION').decode().strip().replace(' ', '-')
        if m.get('format') != 1: bad.append('the manifest has no "format": 1')
        if test:                                                      # not for the public: a test version says so
            if not re.search(r'\btest \d+$', top): bad.append(f'the name {top} does not end in "test" and a number')
        elif f'-v{v}-' not in top or not re.search(r'-Windows-x64$', top): bad.append(f'the name {top} does not say version {v}, Windows and x64')
    return bad
def main():
    test = '--test' in sys.argv; sys.argv[:] = [a for a in sys.argv if a != '--test']
    if len(sys.argv) != 3: sys.exit(__doc__)
    folder, out = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(); top = out.stem
    if out.exists(): sys.exit(f'{out} is there already')
    files = {p.relative_to(folder).as_posix(): p for p in sorted(folder.rglob('*')) if p.is_file() and '__pycache__' not in p.parts}      # Python writes those when a test runs in the release folder, with this PC's folders in them
    with zipfile.ZipFile(out, 'x', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for r, p in files.items(): z.write(p, f'{top}/{r}')
    with zipfile.ZipFile(out) as z: bad = look(z, top, files, test)
    if bad: print(*bad, sep='\n'); return 1
    h = hashlib.sha256(out.read_bytes()).hexdigest(); Path(str(out) + '.sha256').write_text(f'{h}  {out.name}\n', 'utf8', newline='\n'); print(f'{out.name}: {len(files)} files, {out.stat().st_size / 1e6:.0f} MB, sha256 {h}'); return 0
if __name__ == '__main__': sys.exit(main())
