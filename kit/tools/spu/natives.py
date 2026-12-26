"""The game's lists about its SPU programs, for translate.py and tools/game_file.py.
natives: what the port does natively. A line, ; begins an explanation:
  IMAGE SHA-1 ADDRESS spu_NAME changes REGISTER ... reads REGISTER ...                      a loop, ADDRESS is its head: void(ls, bias, V& changed .., V read ..) does as many rounds as it likes, but not the last one
  IMAGE SHA-1 ADDRESS spu_NAME function [jumps]                                             a whole function: u32(c, ls) returns where it goes on, or 0 if it did nothing. jumps: that may also be another place of the same program
  IMAGE SHA-1 ADDRESS spu_NAME until ADDRESS changes REGISTER ... reads REGISTER ...        a piece inside a function: bool(c, ls, V read .., V& changed ..); false: it did nothing
  IMAGE SHA-1 closely                                                                       this program is translated closely, without the rules that take apart what belongs together (translate.py, CLOSELY)
  IMAGE SHA-1 ADDRESS entry                                                                 a place where one of them goes on, so it must be enterable
repairs: mistakes of the game in an SPU program. A line: IMAGE SHA-1 ADDRESS OLD NEW ; why        ADDRESS: in local store, as the program is linked; OLD, NEW: the instruction there and the one that takes its place"""
import re, sys
from pathlib import Path
def entries(path):                                                     # in the order of the list: (kind, image, sha, address, function, registers it changes, registers it reads, where it goes on)
    o = []; seen = {}
    for n, l in enumerate(Path(path).read_text('utf8').splitlines(), 1):
        l = re.sub(r'(?:^|\s);.*$', '', l).strip()
        if not l: continue
        if m := re.fullmatch(r'([\w.]+)\s+([0-9a-f]{40})\s+closely', l): o.append(('closely', m[1], m[2], -1, None, (), (), 0)); continue
        m = re.fullmatch(r'([\w.]+)\s+([0-9a-f]{40})\s+([0-9A-F]{1,5})\s+(?:(entry)|(spu_[a-z0-9_]+)\s+(?:(function)(\s+jumps)?|(?:until\s+([0-9A-F]{1,5})\s+)?changes((?:\s+\d+)+)\s+reads((?:\s+\d+)*)))', l)
        if not m: sys.exit(f'{path}, line {n}: not IMAGE SHA-1 ADDRESS spu_NAME changes REGISTERS reads REGISTERS (or: function, until ADDRESS changes .. reads .., entry): {l}')
        a, b = ([int(x) for x in (m[k] or '').split()] for k in (9, 10)); at = m[1], int(m[3], 16); kind = 'entry' if m[4] else 'function' if m[6] else 'piece' if m[8] else 'loop'
        if any(x > 127 for x in a + b) or len(set(a + b)) != len(a + b): sys.exit(f'{path}, line {n}: a register above 127, or one that stands there twice')
        if at[1] % 4 or (m[8] and int(m[8], 16) % 4): sys.exit(f'{path}, line {n}: an address that no instruction can have')
        for x in (('entry', at) if m[4] else at, m[5]):
            if x is None: continue
            if x in seen: sys.exit(f'{path}, line {n}: {m[5] if x == m[5] else f"{m[1]} {m[3]}"} stands there twice, first in line {seen[x]}')
            seen[x] = n
        o.append((kind, m[1], m[2], at[1], m[5], tuple(a), tuple(b), int(m[8], 16) if m[8] else bool(m[7])))
    return o
def natives(path): return {(i, s, a): (f, c, r) for k, i, s, a, f, c, r, _ in entries(path) if k == 'loop'}
def pieces(path):                                                      # whole functions, pieces that are skipped, functions that may go on elsewhere, places that must be enterable
    e = entries(path); return {(i, s, a): f for k, i, s, a, f, *_ in e if k == 'function'}, {(i, s, a): (f, to, c, r) for k, i, s, a, f, c, r, to in e if k == 'piece'}, {f for k, _, _, _, f, _, _, j in e if k == 'function' and j}, {(i, s, a) for k, i, s, a, *_ in e if k == 'entry'}, {s for k, _, s, *_ in e if k == 'closely'}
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
