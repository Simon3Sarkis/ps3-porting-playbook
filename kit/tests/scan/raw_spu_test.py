"""The search for registers of raw SPUs (tools/scan/raw_spu.py) in made-up code: python tests/scan/raw_spu_test.py [raw_spu.py]        no game, at once"""
import importlib.util, sys
from pathlib import Path
from types import SimpleNamespace
q = importlib.util.spec_from_file_location('raw_spu', sys.argv[1] if len(sys.argv) > 1 else Path(__file__).resolve().parents[2] / 'tools/scan/raw_spu.py'); R = importlib.util.module_from_spec(q); sys.path.insert(0, str(Path(q.origin).parent)); q.loader.exec_module(R); bad = 0
D = lambda op, d, a, i: op << 26 | d << 21 | a << 16 | i & 0xFFFF
addis = lambda d, a, i: D(15, d, a, i); addi = lambda d, a, i: D(14, d, a, i); stw = lambda d, a, i=0: D(36, d, a, i); lwz = lambda d, a, i=0: D(32, d, a, i); bne = lambda by: D(16, 4, 30, by & 0xFFFC); NOP = 0x60000000; BLR = 0x4E800020
def say(what, code, want):
    global bad; got = [((f.at - 0x1000) // 4, f.offset) for f in R.find(SimpleNamespace(words={0x1000 + 4 * i: w for i, w in enumerate(code)}))[0]]; ok = got == want; bad += not ok; print('ok  ' if ok else 'BAD ', what, '' if ok else got)
say('a register in a straight line', [addis(9, 3, -0x1FFC), stw(4, 9, 0x401C), BLR], [(1, 0x4401C)])
say('one address in front of a loop, another one made inside of it', [addis(27, 3, -0x1FFC), addi(27, 27, 0x3004), NOP, stw(4, 27), addis(11, 3, -0x1FFC), lwz(7, 11, 0x322C), bne(-12), BLR], [(3, 0x43004), (5, 0x4322C)])
say('what is overwritten is not known any more', [addis(27, 3, -0x1FFC), addi(27, 27, 0x3004), addi(27, 5, 8), NOP, stw(4, 27), bne(-8), BLR], [])
print('all right' if not bad else f'{bad} bad'); sys.exit(bad != 0)
