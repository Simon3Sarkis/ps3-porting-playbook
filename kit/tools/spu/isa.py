"""SPU instruction formats and names (Synergistic Processor Unit ISA 1.2). decode(word) -> Insn or None."""
from collections import namedtuple
Insn = namedtuple('Insn', 'op t a b c i')   # register numbers, i: immediate (signed where the ISA extends the sign)
RR = {0x1c4: 'lqx', 0x144: 'stqx', 0x1d4: 'cbx', 0x1d5: 'chx', 0x1d6: 'cwx', 0x1d7: 'cdx', 0x0c8: 'ah', 0x0c0: 'a', 0x048: 'sfh', 0x040: 'sf', 0x340: 'addx', 0x0c2: 'cg', 0x342: 'cgx', 0x341: 'sfx', 0x042: 'bg', 0x343: 'bgx',
      0x3c4: 'mpy', 0x3cc: 'mpyu', 0x3c5: 'mpyh', 0x3c7: 'mpys', 0x3c6: 'mpyhh', 0x346: 'mpyhha', 0x3ce: 'mpyhhu', 0x34e: 'mpyhhau', 0x2a5: 'clz', 0x2b4: 'cntb', 0x1b6: 'fsmb', 0x1b5: 'fsmh', 0x1b4: 'fsm', 0x1b2: 'gbb', 0x1b1: 'gbh', 0x1b0: 'gb',
      0x0d3: 'avgb', 0x053: 'absdb', 0x253: 'sumb', 0x2b6: 'xsbh', 0x2ae: 'xshw', 0x2a6: 'xswd', 0x0c1: 'and', 0x2c1: 'andc', 0x041: 'or', 0x2c9: 'orc', 0x1f0: 'orx', 0x241: 'xor', 0x0c9: 'nand', 0x049: 'nor', 0x249: 'eqv',
      0x05f: 'shlh', 0x05b: 'shl', 0x1db: 'shlqbi', 0x1df: 'shlqby', 0x1cf: 'shlqbybi', 0x05c: 'roth', 0x058: 'rot', 0x1dc: 'rotqby', 0x1cc: 'rotqbybi', 0x1d8: 'rotqbi', 0x05d: 'rothm', 0x059: 'rotm', 0x1dd: 'rotqmby', 0x1cd: 'rotqmbybi', 0x1d9: 'rotqmbi', 0x05e: 'rotmah', 0x05a: 'rotma',
      0x3d8: 'heq', 0x258: 'hgt', 0x2d8: 'hlgt', 0x3d0: 'ceqb', 0x3c8: 'ceqh', 0x3c0: 'ceq', 0x250: 'cgtb', 0x248: 'cgth', 0x240: 'cgt', 0x2d0: 'clgtb', 0x2c8: 'clgth', 0x2c0: 'clgt',
      0x1a8: 'bi', 0x1aa: 'iret', 0x1ab: 'bisled', 0x1a9: 'bisl', 0x128: 'biz', 0x129: 'binz', 0x12a: 'bihz', 0x12b: 'bihnz', 0x1ac: 'hbr',
      0x2c4: 'fa', 0x2cc: 'dfa', 0x2c5: 'fs', 0x2cd: 'dfs', 0x2c6: 'fm', 0x2ce: 'dfm', 0x35c: 'dfma', 0x35d: 'dfms', 0x35e: 'dfnms', 0x35f: 'dfnma', 0x1b8: 'frest', 0x1b9: 'frsqest', 0x3d4: 'fi', 0x3b9: 'frds', 0x3b8: 'fesd', 0x3c2: 'fceq', 0x3ca: 'fcmeq', 0x2c2: 'fcgt', 0x2ca: 'fcmgt', 0x3ba: 'fscrwr', 0x398: 'fscrrd',
      0x000: 'stop', 0x140: 'stopd', 0x001: 'lnop', 0x201: 'nop', 0x002: 'sync', 0x003: 'dsync', 0x00c: 'mfspr', 0x10c: 'mtspr', 0x00d: 'rdch', 0x00f: 'rchcnt', 0x10d: 'wrch'}
RI7 = {0x1f4: 'cbd', 0x1f5: 'chd', 0x1f6: 'cwd', 0x1f7: 'cdd', 0x07f: 'shlhi', 0x07b: 'shli', 0x1fb: 'shlqbii', 0x1ff: 'shlqbyi', 0x07c: 'rothi', 0x078: 'roti', 0x1fc: 'rotqbyi', 0x1f8: 'rotqbii', 0x07d: 'rothmi', 0x079: 'rotmi', 0x1fd: 'rotqmbyi', 0x1f9: 'rotqmbii', 0x07e: 'rotmahi', 0x07a: 'rotmai'}
RRR = {8: 'selb', 0xb: 'shufb', 0xc: 'mpya', 0xd: 'fnms', 0xe: 'fma', 0xf: 'fms'}
RI8 = {0x1da: 'csflt', 0x1d8: 'cflts', 0x1db: 'cuflt', 0x1d9: 'cfltu'}
RI10 = {0x34: 'lqd', 0x24: 'stqd', 0x1d: 'ahi', 0x1c: 'ai', 0x0d: 'sfhi', 0x0c: 'sfi', 0x74: 'mpyi', 0x75: 'mpyui', 0x16: 'andbi', 0x15: 'andhi', 0x14: 'andi', 0x06: 'orbi', 0x05: 'orhi', 0x04: 'ori', 0x46: 'xorbi', 0x45: 'xorhi', 0x44: 'xori', 0x7f: 'heqi', 0x4f: 'hgti', 0x5f: 'hlgti',
        0x7e: 'ceqbi', 0x7d: 'ceqhi', 0x7c: 'ceqi', 0x4e: 'cgtbi', 0x4d: 'cgthi', 0x4c: 'cgti', 0x5e: 'clgtbi', 0x5d: 'clgthi', 0x5c: 'clgti'}
RI16 = {0x061: 'lqa', 0x041: 'stqa', 0x067: 'lqr', 0x047: 'stqr', 0x083: 'ilh', 0x082: 'ilhu', 0x081: 'il', 0x0c1: 'iohl', 0x065: 'fsmbi', 0x064: 'br', 0x060: 'bra', 0x066: 'brsl', 0x062: 'brasl', 0x042: 'brnz', 0x040: 'brz', 0x046: 'brhnz', 0x044: 'brhz'}
RI18 = {0x21: 'ila', 0x08: 'hbra', 0x09: 'hbrr'}
sx = lambda x, n: ((x & ((1 << n) - 1)) ^ (1 << (n - 1))) - (1 << (n - 1))
def decode(w):
    t, a, b = w & 127, w >> 7 & 127, w >> 14 & 127
    if w >> 28 in RRR: return Insn(RRR[w >> 28], w >> 21 & 127, a, b, t, 0)
    if w >> 25 in RI18: return Insn(RI18[w >> 25], t, 0, 0, 0, w >> 7 & 0x3FFFF)
    if w >> 24 in RI10: return Insn(RI10[w >> 24], t, a, 0, 0, sx(w >> 14, 10))
    if w >> 23 in RI16: return Insn(RI16[w >> 23], t, 0, 0, 0, sx(w >> 7, 16))
    if w >> 22 in RI8: return Insn(RI8[w >> 22], t, a, 0, 0, w >> 14 & 255)
    k = w >> 21
    if k in RI7: return Insn(RI7[k], t, a, 0, 0, sx(b, 7))
    return Insn(RR[k], t, a, b, 0, w >> 14 & 127 if k != 0 else w & 0x3FFF) if k in RR else None
BRANCH = {'br', 'bra', 'brsl', 'brasl', 'brnz', 'brz', 'brhnz', 'brhz'}
def target(pc, i):  # above 0x40000: the copy of a function that is built into its caller (translate.py, Program.build_in)
    if i.op == 'bra' and i.i >= 0x40000: return i.i * 4
    return (i.i * 4 & 0x3FFFF) if i.op in ('bra', 'brasl') else (pc + i.i * 4 & 0x3FFFF) | pc & ~0x3FFFF
