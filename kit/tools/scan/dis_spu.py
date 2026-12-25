"""Disassemble SPU code: python -I tools/scan/dis_spu.py FILE BASE FROM:COUNT...   FILE is raw (a program from exe/*/spu, or a local store written with TMX_DUMP: BASE 0)."""
import struct, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'spu'))
from isa import *
CH = {0: 'EventStat', 1: 'EventMask', 2: 'EventAck', 3: 'SigNotify1', 4: 'SigNotify2', 7: 'WrDec', 8: 'RdDec', 11: 'EventStatMask', 13: 'MachStat', 14: 'WrSRR0', 15: 'RdSRR0', 16: 'LSA', 17: 'EAH', 18: 'EAL', 19: 'Size', 20: 'TagID', 21: 'Cmd', 22: 'WrTagMask', 23: 'WrTagUpd', 24: 'RdTagStat', 27: 'RdAtomicStat', 28: 'WrOutMbox', 29: 'RdInMbox', 30: 'WrOutIntrMbox'}
d = Path(sys.argv[1]).read_bytes(); base = int(sys.argv[2], 16)
for q in sys.argv[3:]:
    at, _, n = q.partition(':'); at = int(at, 16); print()
    for pc in range(at, at + 4 * int(n or 16), 4):
        w = struct.unpack_from('>I', d, pc - base)[0]; i = decode(w)
        if not i: print(f'{pc:05X} {w:08X} ?'); continue
        x = f'-> {target(pc, i):05X}' if i.op in BRANCH else f'[{i.i * 4 & 0x3FFF0:05X}]' if i.op in ('lqa', 'stqa') else f'[{pc + i.i * 4 & 0x3FFF0:05X}]' if i.op in ('lqr', 'stqr') else f'{i.i * 16:X}(r{i.a})' if i.op in ('lqd', 'stqd') else f'{i.i} ({i.i & 0x3FFFF:X})' if i.i else ''
        if i.op in ('rdch', 'rchcnt', 'wrch'): print(f'{pc:05X} {i.op:8} r{i.t}, {CH.get(i.a, i.a)}'); continue
        print(f'{pc:05X} {i.op:8} t{i.t} a{i.a} b{i.b} c{i.c} {x}')
