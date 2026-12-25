"""List a PSARC archive (zlib or lzma). usage: python -I psarc_list.py FILE...   Prints entry counts by extension and samples."""
import collections, lzma, struct, sys, zlib

def names(path):
    with open(path, "rb") as f:
        h = f.read(32)
        magic, ver, comp, toc, esz, n, block, flags = struct.unpack(">4sI4sIIIII", h)
        assert magic == b"PSAR", path
        t = f.read(toc - 32)
        w = next(k for k in (2, 3, 4) if 256 ** k >= block)
        ent = [(int.from_bytes(t[i*esz+16:i*esz+20], "big"), int.from_bytes(t[i*esz+20:i*esz+25], "big"), int.from_bytes(t[i*esz+25:i*esz+30], "big")) for i in range(n)]
        z = t[n*esz:]; sizes = [int.from_bytes(z[i:i+w], "big") for i in range(0, len(z) - w + 1, w)]
        def read(e):
            k, size, off = e; f.seek(off); out = b""
            while len(out) < size:
                s = sizes[k]; k += 1; raw = f.read(s or block)
                if s and raw[:1] == b"\x78": raw = zlib.decompress(raw)
                elif s and comp == b"lzma": raw = lzma.decompress(raw)
                out += raw
            return out
        return comp, n, read(ent[0]).decode("latin1").split("\n"), [e[1] for e in ent[1:]]
for p in sys.argv[1:]:
    comp, n, nm, sz = names(p)
    c, b = collections.Counter(), collections.Counter()
    for a, s in zip(nm, sz): x = a.rsplit(".", 1)[-1].lower(); c[x] += 1; b[x] += s
    print(p.rsplit("/", 1)[-1], comp.decode(), n - 1, "files:", ", ".join(f"{x} {k} ({b[x]/1e6:.1f} MB)" for x, k in c.most_common(14)))
    print("   e.g.", nm[:4])
