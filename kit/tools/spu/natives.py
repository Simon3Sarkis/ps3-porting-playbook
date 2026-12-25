"""The game's lists about its SPU programs, for translate.py and tools/game_file.py.
natives: loops that the port does natively. A line: IMAGE SHA-1 ADDRESS FUNCTION changes REGISTER ... reads REGISTER ... ; why
repairs: mistakes of the game in an SPU program. A line: IMAGE SHA-1 ADDRESS OLD NEW ; why        ADDRESS: in local store, as the program is linked; OLD, NEW: the instruction there and the one that takes its place"""
import re, sys
from pathlib import Path
def natives(path):
    o = {}; seen = {}
    for n, l in enumerate(Path(path).read_text('utf8').splitlines(), 1):
        l = re.sub(r'(?:^|\s);.*$', '', l).strip()
        if not l: continue
        m = re.fullmatch(r'([\w.]+)\s+([0-9a-f]{40})\s+([0-9A-F]{1,5})\s+(spu_[a-z0-9_]+)\s+changes((?:\s+\d+)+)\s+reads((?:\s+\d+)*)', l)
        if not m: sys.exit(f'{path}, line {n}: not IMAGE SHA-1 ADDRESS spu_NAME changes REGISTERS reads REGISTERS: {l}')
        a, b = ([int(x) for x in m[k].split()] for k in (5, 6)); at = m[1], int(m[3], 16)
        if any(x > 127 for x in a + b) or len(set(a + b)) != len(a + b): sys.exit(f'{path}, line {n}: a register above 127, or one that stands there twice')
        for x in (at, m[4]):
            if x in seen: sys.exit(f'{path}, line {n}: {m[4] if x == m[4] else f"{m[1]} {m[3]}"} stands there twice, first in line {seen[x]}')
            seen[x] = n
        o[m[1], m[2], at[1]] = m[4], tuple(a), tuple(b)
    return o
def repairs(path):
    o = {}
    for n, l in enumerate(Path(path).read_text('utf8').splitlines(), 1):
        l = re.sub(r'(?:^|\s);.*$', '', l).strip()
        if not l: continue
        m = re.fullmatch(r'([\w.]+)\s+([0-9a-f]{40})\s+([0-9A-F]{1,5})\s+([0-9A-F]{8})\s+([0-9A-F]{8})', l)
        if not m or int(m[3], 16) % 4 or m[4] == m[5]: sys.exit(f'{path}, line {n}: not IMAGE SHA-1 ADDRESS OLD NEW: {l}')
        k = m[1], m[2], int(m[3], 16)
        if any(x[0] == k[0] and x[2] == k[2] for x in o): sys.exit(f'{path}, line {n}: {m[1]} {m[3]} stands there twice')
        o[k] = int(m[4], 16), int(m[5], 16)
    return o
