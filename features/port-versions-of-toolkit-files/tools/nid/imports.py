"""Names of the game's imported functions: python tools/nid/imports.py [LIBRARY ...]; without arguments the ones without a name."""
import hashlib, re, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
SUFFIX = bytes.fromhex('6759659904250490566427499489741A')
def nid(name): return int.from_bytes(hashlib.sha1(name.encode() + SUFFIX).digest()[:4], 'little')
def names(): return {nid(n): n for l in open(ROOT / 'tools/nid/names.txt') if ':' in l for n in l.split(':', 1)[1].split()}
def imports(): return [(m[1], int(m[2], 16), int(m[3], 16)) for m in re.finditer(r'\{"(\w+)", 0x(\w+), 0x(\w+)\}', open(ROOT / 'generated/ppu/ppu_table.cpp').read())]
if __name__ == '__main__':
    known = names(); want = sys.argv[1:]; every = imports()
    print(sum(n in known for _, n, _ in every), 'of', len(every), 'named')
    for lib, n, stub in every:
        if (lib in want) if want else n not in known: print(f'{lib:22} {n:08X} stub {stub:X} {known.get(n, "?")}')
