"""SPU programs that lie in files of their own ([data] in game.txt): python tools/scan/spu_files.py FILE ... FOLDER
The console's sound decoders are of this kind: position independent, read into memory and copied to an SPU wherever there is room. Where in the game's memory they stand is found out while the game runs (spu_threads.cpp, `Wanderer`).
Files that are no SPU programs are passed over. Writes FOLDER/index.json and a copy of each program. The functions named in the file's own table are entries: such a program is called through addresses that nobody can follow beforehand."""
import json, struct, sys
from pathlib import Path
out = Path(sys.argv[-1]); out.mkdir(parents=True, exist_ok=True); progs = []
for f in map(Path, sys.argv[1:-1]):
    b = f.read_bytes()
    if b[:7] != b'\x7fELF\1\2\1' or b[19] != 23: print(f.name, 'is no SPU program'); continue
    h = struct.unpack_from('>HHIIIIIHHHHHH', b, 16); ph = [struct.unpack_from('>8I', b, h[4] + 32 * i) for i in range(h[9])]; sh = [struct.unpack_from('>10I', b, h[5] + 40 * i) for i in range(h[11])]
    entries = sorted({struct.unpack_from('>I', b, s[4] + 16 * i + 4)[0] for s in sh if s[1] == 2 for i in range(s[5] // 16) if b[s[4] + 16 * i + 12] & 15 == 2})
    (out / f'{f.stem}.elf').write_bytes(b); progs.append(dict(kind='elf', name=f.stem, va=0, size=len(b), image=f'{f.stem}.elf', entry=h[3], anywhere=True, entries=entries, loads=[dict(at=x[2], file=x[1], bytes=x[4], memory=x[5], code=bool(x[6] & 1)) for x in ph if x[0] == 1])); print(f.name, f'{len(entries)} functions named')
json.dump(dict(programs=progs), open(out / 'index.json', 'w'), indent=1)
