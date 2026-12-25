"""The names of library functions (tools/nid/names.txt): no two of them have the same number, and none belongs to a function that the runtime has under its number: python tests/scan/names_test.py        no game"""
import re, sys
from pathlib import Path
K = Path(__file__).resolve().parents[2]; sys.path.insert(0, str(K / 'tools/nid')); import imports
all_ = [n for l in open(K / 'tools/nid/names.txt') if ':' in l for n in l.split(':', 1)[1].split()]; bad = 0; by = {}
def say(ok, what): global bad; bad += not ok; print('ok  ' if ok else 'BAD ', what)
for n in set(all_): by.setdefault(imports.nid(n), []).append(n)
say(all(len(v) == 1 for v in by.values()), f'{len(by)} names, each with a number of its own')
own = {int(x, 16) for p in (K / 'runtime/src').glob('*.cpp') for x in re.findall(r'\bLIB\(nid_([0-9A-F]{8})\)', p.read_text('utf8'))}; say(not own & by.keys(), f'none of the {len(own)} functions that the runtime has by their number got a name: it would no longer be found')
say({imports.names().get(x) for x in (0x8325E02D, 0xC6328CAA, 0xDC09357E)} == {'cellMicInit', 'cellMicEnd', 'cellGcmSetFlip'}, 'three numbers of the old microphone and picture calls have their names')
sys.exit(bad != 0)
