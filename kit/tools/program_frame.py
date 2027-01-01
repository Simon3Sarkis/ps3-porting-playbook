"""The tables of a game's program, for [program] frame in game.txt:   python program_frame.py PROGRAM.elf OUT.txt      (the file that RPCS3 makes, exe/... of the game)
A player's copy can hold the program unlocked already, written by another tool: the same bytes in the console's memory, and other tables, gaps and ends in the file. The setup lays them into these tables, and the
file is then the same as the one that RPCS3 makes, to the byte (launcher/src/opened.h). Only numbers come out: where each piece lies and how long it is. Nothing of the program itself, so the list may go with a release.
It says so and writes nothing if the program has bytes outside of what its tables name: then only files with the very same sum are taken."""
import struct, sys
from pathlib import Path
def frame(d):
    if d[:7] != b'\x7fELF\2\2\1': raise ValueError('this is no decrypted program of the console')
    ph, sh = struct.unpack_from('>QQ', d, 32); (es, pn, ss, sn) = struct.unpack_from('>HHHH', d, 54)
    if es != 56 or (sn and ss != 64) or ph + 56 * pn > len(d) or sh + 64 * sn > len(d): raise ValueError('its tables are damaged')
    r = bytearray(len(d)); P = [d[ph + 56 * i:ph + 56 * i + 56] for i in range(pn)]; S = [d[sh + 64 * i:sh + 64 * i + 64] for i in range(sn)] if sh else []
    for p in P:
        kind, _, at, _, _, n, room, _ = struct.unpack('>IIQQQQQQ', p)
        if kind == 1 and room: r[at:at + n] = d[at:at + n]
    r[:64] = d[:64]; r[ph:ph + 56 * pn] = b''.join(P)
    if S: r[sh:sh + 64 * sn] = b''.join(S)
    if bytes(r) != d: raise ValueError('there are bytes in it that no table names')
    return ['elf ' + d[:64].hex()] + ['piece ' + p.hex() for p in P] + ['section ' + s.hex() for s in S]
if __name__ == '__main__':
    if len(sys.argv) != 3: sys.exit(__doc__)
    try: v = frame(Path(sys.argv[1]).read_bytes())
    except ValueError as e: sys.exit(f'{sys.argv[1]}: {e}')
    Path(sys.argv[2]).write_bytes(('; Where the pieces of the program lie in its file: numbers only, made by tools/program_frame.py\n' + '\n'.join(v) + '\n').encode()); print(f'{len(v)} lines')
