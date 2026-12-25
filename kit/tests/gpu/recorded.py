"""Reads recorded SPU jobs (build/capture/jobs/*.jobs, made by runtime/src/watch.cpp): jobs(file) with name, picture, time, registers, local store, tape"""
import mmap, struct
LS = 0x40000; HEAD = 72 + 16 + 16 + 16 * 56
class Job:
    def __init__(s, m, at):
        s.m = m; s.name = m[at+8:at+48].split(b'\0')[0].decode(); s.program = s.name[:2]; s.bytes, s.bias, s.pc, s.back, _, _ = struct.unpack_from('<6I', m, at+48); s.at, s.ms, s.flip, s.loaded, s.spu, s.tape = struct.unpack_from('<ddIIII', m, at+72); s.body = at + HEAD; s.sides = 1 if struct.unpack_from('<I', m, at+4)[0] == 2 else 2
    def register(s, i): return struct.unpack_from('<4I', s.m, s.body + 16*i)[3]                                 # the first word
    def local(s, a, n): a &= 0x3FFFF; return s.m[s.body + 2048 + a:s.body + 2048 + a + n]
    def cache(s, k, n):                                                                                          # the job's k-th input that stays in the cache
        c = s.register(3) & 0x3FFF0; return s.local(struct.unpack('>I', s.local(c + 4 + 4*k, 4))[0], n)
    def io(s, n): c = s.register(3) & 0x3FFF0; return s.local(struct.unpack('>I', s.local(c, 4))[0], n)
    def user(s, n): d = s.register(4) & 0x3FFF0; h = s.local(d, 48); return s.local(d + 48 + ((struct.unpack_from('>H', h, 10)[0] + struct.unpack_from('>I', h, 36)[0]) & ~7), n)
    def pieces(s):                                                                                               # transfers: out of the local store?, local address, address, bytes
        o = s.body + s.sides * (2048 + LS); w = struct.unpack_from(f'<{s.tape//4}I', s.m, o); p = 0
        while p < len(w):
            if w[p] & 0xFF in (1, 2, 3, 4): p += 2
            else: n = w[p+4]; yield w[p+1], w[p+2], w[p+3], s.m[o + (p+5)*4:o + (p+5)*4 + n]; p += 5 + (n + 3) // 4
def jobs(file):
    f = open(file, 'rb'); m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ); at = 0
    while at < len(m): j = Job(m, at); yield j; at += j.bytes
