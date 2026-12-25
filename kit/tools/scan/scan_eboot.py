"""Survey a decrypted PS3 executable: how much work would a static recompilation be?

usage: python -I scan_eboot.py EBOOT.elf [--json out.json]

Reads the file only. Reports segments, function descriptors, reachable-by-shape instruction statistics,
indirect jumps, system calls, imports per library and embedded SPU programs.
"""
import collections
import json
import re
import struct
import sys

import numpy as np

SPU_MACHINE, PPC64 = 23, 21


class Elf:
    def __init__(self, data):
        self.d = data
        if data[:4] != b"\x7fELF" or data[4] != 2 or self.u16(18) != PPC64:
            raise SystemExit("not a big-endian PPC64 ELF (still encrypted?)")
        self.entry, ph, sh = struct.unpack_from(">QQQ", data, 24)
        pn, sn = self.u16(56), self.u16(60)
        self.seg = []
        for i in range(pn):
            t, fl, off, va, _, fsz, msz, _ = struct.unpack_from(">IIQQQQQQ", data, ph + 56 * i)
            self.seg.append(dict(type=t, flags=fl, off=off, va=va, fsz=fsz, msz=msz))
        self.sec = []
        for i in range(sn if sh and sh + 64 * sn <= len(data) else 0):
            _, t, fl, va, off, sz = struct.unpack_from(">IIQQQQ", data, sh + 64 * i)
            self.sec.append(dict(type=t, flags=fl, va=va, off=off, size=sz))

    def u8(self, o): return self.d[o]
    def u16(self, o): return struct.unpack_from(">H", self.d, o)[0]
    def u32(self, o): return struct.unpack_from(">I", self.d, o)[0]

    def off(self, va):
        for s in self.seg:
            if s["type"] == 1 and s["va"] <= va < s["va"] + s["fsz"]:
                return va - s["va"] + s["off"]
        return None

    def cstr(self, va, limit=80):
        o = self.off(va)
        if o is None:
            return None
        return self.d[o:o + limit].split(b"\0")[0].decode("ascii", "replace")


def imports(e):
    """Import stubs, through the process-parameter segment PT 0x60000002."""
    libs = collections.OrderedDict()
    for s in e.seg:
        if s["type"] != 0x60000002:
            continue
        p, end = e.u32(s["off"] + 24), e.u32(s["off"] + 28)
        while p < end:
            o = e.off(p)
            size, nfun, nvar = e.u8(o) or 0x2C, e.u16(o + 6), e.u16(o + 8)
            name, nids = e.cstr(e.u32(o + 16)), e.off(e.u32(o + 20))
            L = libs.setdefault(name, dict(nids=[], variables=0))
            L["nids"] += [f"{e.u32(nids + 4 * i):08X}" for i in range(nfun)]
            L["variables"] += nvar
            p += size
    return libs


def spu_images(e):
    """Whole SPU ELFs (32-bit, machine 23) anywhere in the file."""
    out = []
    for m in re.finditer(rb"\x7fELF\x01\x02\x01", e.d):
        b = m.start()
        if e.u16(b + 18) != SPU_MACHINE:
            continue
        entry, ph = e.u32(b + 24), e.u32(b + 28)
        code = size = 0
        loads = []
        for i in range(e.u16(b + 44)):
            t, off, va, _, fsz, msz, fl, _ = struct.unpack_from(">8I", e.d, b + ph + 32 * i)
            if t == 1:
                size += fsz
                code += fsz if fl & 1 else 0
                loads.append(f"{va:05X}+{fsz:X}{'x' if fl & 1 else ''}")
        va = next((s["va"] + b - s["off"] for s in e.seg if s["type"] == 1 and s["off"] <= b < s["off"] + s["fsz"]), None)
        out.append(dict(file=b, va=va, entry=entry, bytes=size, instructions=code // 4, loads=loads))
    return out


def raw_spu(e, known):
    """Code outside whole ELFs that looks like SPU: dense `bi $0` / `stqd $0,16($1)` far from PPU text."""
    w = np.frombuffer(e.d[:len(e.d) & ~3], ">u4")
    hits = np.flatnonzero((w == 0x35000000) | (w == 0x24004080)) * 4
    text = [(s["off"], s["off"] + s["size"]) for s in e.sec if s["flags"] & 4]
    spans = [(k["file"], k["file"] + k["bytes"] + 0x400) for k in known]
    hits = [int(h) for h in hits if not any(a <= h < b for a, b in text + spans)]
    groups = []
    for h in hits:
        if groups and h - groups[-1][1] < 0x1000:
            groups[-1][1], groups[-1][2] = h, groups[-1][2] + 1
        else:
            groups.append([h, h, 1])
    return [dict(file=a, bytes=b - a + 4, returns=n) for a, b, n in groups if n >= 3]


def code(e):
    ex = [s for s in e.sec if s["flags"] & 4 and s["type"] == 1] or \
         [dict(off=s["off"], va=s["va"], size=s["fsz"]) for s in e.seg if s["type"] == 1 and s["flags"] & 1]
    r = collections.Counter()
    calls, sysc, bctr, vmx, forms = set(), collections.Counter(), [], collections.Counter(), collections.Counter()
    lo, hi = min(s["va"] for s in ex), max(s["va"] + s["size"] for s in ex)
    for s in ex:
        w = np.frombuffer(e.d, ">u4", s["size"] // 4, s["off"]).astype(np.uint32)
        op = w >> 26
        r["words"] += len(w)
        for k, n in zip(*np.unique(op, return_counts=True)):
            forms[int(k)] += int(n)
        bl = np.flatnonzero((op == 18) & (w & 3 == 1))
        d = (w[bl] & 0x03FFFFFC).astype(np.int64)
        d = np.where(d & 0x02000000, d - 0x04000000, d)
        t = s["va"] + bl * 4 + d
        calls.update(int(x) for x in t[(t >= lo) & (t < hi)])
        r["direct calls"] += len(bl)
        bctr += [int(s["va"] + 4 * i) for i in np.flatnonzero(w == 0x4E800420)]
        r["indirect calls"] += int(np.count_nonzero(w == 0x4E800421))
        r["returns"] += int(np.count_nonzero(w == 0x4E800020))
        r["float"] += int(np.count_nonzero((op == 59) | (op == 63)))
        r["VMX"] += int(np.count_nonzero(op == 4))
        x = w[op == 31] >> 1 & 1023
        r["reservation loads"] += int(np.count_nonzero((x == 20) | (x == 84)))
        r["timebase reads"] += int(np.count_nonzero(x == 371))
        for i in np.flatnonzero(w == 0x44000002):
            num = next((int(w[j]) & 0xFFFF for j in range(i - 1, max(i - 12, -1), -1) if int(w[j]) >> 16 == 0x3960), None)
            sysc[num] += 1
    return dict(r), calls, bctr, sysc, (lo, hi)


def descriptors(e, lo, hi):
    """{code, toc} pairs with the entry point's TOC."""
    toc = e.u32(e.off(e.entry) + 4)
    found = set()
    for s in e.seg:
        if s["type"] != 1 or s["flags"] & 1 and s["va"] + s["fsz"] <= hi:
            continue
        w = np.frombuffer(e.d, ">u4", s["fsz"] // 4, s["off"])
        i = np.flatnonzero(w[1:] == toc)
        c = w[i]
        found.update(int(x) for x in c[(c >= lo) & (c < hi) & (c & 3 == 0)])
    return toc, found


def table_jumps(e, bctr):
    """bctr preceded by a table load (lwzx / lwax / ldx) a few instructions before."""
    n = 0
    for a in bctr:
        o = e.off(a)
        for k in range(1, 9):
            w = e.u32(o - 4 * k)
            if w >> 26 == 31 and (w >> 1 & 1023) in (23, 341, 21):
                n += 1
                break
    return n


def main():
    path = sys.argv[1]
    e = Elf(open(path, "rb").read())
    stats, calls, bctr, sysc, (lo, hi) = code(e)
    toc, desc = descriptors(e, lo, hi)
    lib, spu = imports(e), spu_images(e)
    raw = raw_spu(e, spu)
    rep = dict(file=path, size=len(e.d), entry=f"{e.entry:X}", toc=f"{toc:X}", text=[f"{lo:X}", f"{hi:X}"],
               code=stats, descriptor_functions=len(desc), call_targets=len(calls), functions_at_least=len(desc | calls),
               tail_indirect=len(bctr), with_table=table_jumps(e, bctr),
               syscalls={str(k): v for k, v in sorted(sysc.items(), key=lambda x: (x[0] is None, x[0] or 0))},
               imports={k: v for k, v in lib.items()}, spu=spu, raw_spu=raw)
    print(f"{path}: {len(e.d):,} bytes, entry {e.entry:X}, TOC {toc:X}, text {lo:X}-{hi:X}")
    print("segments:", *(f"\n  type {s['type']:X} flags {s['flags']:X} va {s['va']:X} file {s['fsz']:X} mem {s['msz']:X}" for s in e.seg))
    print("code:", ", ".join(f"{k} {v:,}" for k, v in stats.items()))
    print(f"functions: {len(desc):,} descriptors, {len(calls):,} direct call targets, {len(desc | calls):,} together")
    print(f"bctr: {len(bctr)}, {rep['with_table']} with a jump table load nearby")
    print(f"system calls: {sum(sysc.values())} sites, {len(sysc)} different:", rep["syscalls"])
    print(f"imports: {sum(len(v['nids']) for v in lib.values())} functions, {len(lib)} libraries")
    for k, v in sorted(lib.items(), key=lambda x: -len(x[1]["nids"])):
        print(f"  {len(v['nids']):4} {k}" + (f" (+{v['variables']} variables)" if v["variables"] else ""))
    print(f"SPU ELFs: {len(spu)}, {sum(s['instructions'] for s in spu):,} instructions at most")
    for s in spu:
        print(f"  va {s['va'] or 0:X} entry {s['entry']:05X} {s['bytes']:,} bytes  {' '.join(s['loads'])}")
    print(f"other places that look like SPU code: {len(raw)}")
    for s in raw:
        print(f"  file {s['file']:X} about {s['bytes']:,} bytes, {s['returns']} returns/prologues")
    if "--json" in sys.argv:
        json.dump(rep, open(sys.argv[sys.argv.index("--json") + 1], "w"), indent=1)


main()
