"""The pictures before and after programs 14, 17, 24, 13 (and the edge task 00 where it was recorded), put together from recorded SPU jobs, for passes_test.cpp:  python stages_a.py JOBS OUT PICTURE [OUT_B]
PICTURE: the flip in which its jobs ran, or #N: the N-th complete picture of the file (when two ran within one flip). OUT_B: also writes the other half's file (stages.py) for the same picture
The file has the form of stages.py (gpu-effects-b): "TMXS", number of entries; name[24], width, height, bytes of a pixel, bytes; data in the console's byte order. Parameters are named by their address."""
import struct, sys
from pathlib import Path
import numpy as np
B = Path(__file__).resolve().parents[2] / 'gpu-effects-b/tests'
sys.path.insert(0, str(B if B.exists() else Path(__file__).resolve().parents[1])); import stages; from recorded import jobs; from stages import Seen, C0, C1, HALF, AO_A, DEPTH, G0
COUNT = {'14': 64, '17': 220, '24': 160, '13': 64}
def pictures(all_):                                                              # a picture's jobs: from behind the 34s of the last one to the next one's first 14 (22, 33 and 32 come before 14)
    r = []; now = []; done = False
    for j in all_:
        if done and j.program in ('22', '33', '32', '14'): r.append(now); now = []; done = False
        now.append(j); done |= j.program == '34'
    r.append(now); return [x for x in r if all(sum(j.program == p for j in x) == n for p, n in COUNT.items()) and any(j.program == '34' for j in x)]
def main(file, out, picture, out_b=None):
    every = pictures(sorted(jobs(file), key=lambda j: j.at)); which = [every[int(picture[1:])]] if picture[0] == '#' and int(picture[1:]) < len(every) else [x for x in every if any(j.program == '14' and j.flip == int(picture.strip('#')) for j in x)]
    if len(which) != 1: sys.exit(f'{len(which)} complete pictures {picture} in {file}; it has ' + ', '.join(str(next(j.flip for j in x if j.program == '14')) for x in every))
    if out_b: stages.jobs = lambda f: which[0]; [setattr(j, 'flip', 0) for j in which[0]]; stages.main(file, out_b, 0)
    mine = which[0]; by = lambda p: [j for j in mine if j.program == p]; entries = []; missing = []
    def add(name, w, h, size, d): entries.append((name, w, h, size, d[0])) if d[1] else missing.append(name)
    def seen(js, wanted, again=False, s=None):
        s = s or Seen()
        for j in js:
            for o, _, ea, d in j.pieces():
                if (o != 0) == wanted: s.put(ea, d, again or wanted)
        return s
    for p, n in COUNT.items(): print(p, len(by(p)), 'jobs of', n, end='; ')
    a, b = seen(by('14'), 0), seen(by('14'), 1); full = (1280, 704, 4)
    for n, e in (('colour', C0), ('sun', G0), ('depth', DEPTH)): add('14 ' + n, *full, a.image(e, 1280, 704))
    add('14 shade', 640, 352, 4, a.image(AO_A, 640, 352)); add('14 smoke', 640, 352, 8, a.image(C1, 1280, 352)); add('14 lit', *full, b.image(C0, 1280, 704)); add('14 haze', *full, b.image(G0, 1280, 704))
    q, ok = b.image(HALF, 640, 352, 2560); x = np.frombuffer(q, np.uint8).reshape(352, 160, 2, 8).transpose(0, 2, 1, 3).reshape(704, 1280); add('14 alpha', 1280, 704, 1, (x.tobytes(), ok))     # eight pixels of the upper row, eight of the lower
    b = seen(by('24'), 0); s = seen(by('24'), 1); v = b.image(DEPTH, 1280, 704); add('speed', *full, v); add('17 soft', *full, b.image(C1, 1280, 704)); add('24 moved', *full, s.image(C0, 1280, 704))
    a, b = seen(by('13'), 0), seen(by('13'), 1); add('13 toned', *full, b.image(C0, 1280, 704)); add('13 bright', 640, 352, 4, b.image(C1, 640, 352, 2560))
    logs = np.zeros(64, '>f4')
    for j in by('13'):
        u = struct.unpack('>6I', j.user(24))
        for o, _, ea, d in j.pieces():
            if o and u[5] <= ea < u[5] + 4: logs[(u[5] - 0xF5A640) // 4] = struct.unpack('>f', d[:4])[0]
            elif o and ea <= u[5] < ea + len(d): logs[(u[5] - 0xF5A640) // 4] = struct.unpack_from('>f', d, u[5] - ea)[0]
    add('13 logs', 64, 1, 4, (logs.tobytes(), (logs != 0).any())); j = by('13')[0]; add('0195BFB0', 0, 0, 1, (j.cache(0, 32), 1)); add('0195C040', 0, 0, 1, (by('24')[0].cache(0, 16), 1))
    # the edges: what the task (program 00) wrote, when its pieces were recorded
    e = by('34'); s = seen(e, 1); add('00 before', *full, s.image(C0, 1280, 704)); t = [j for j in mine if j.program == '00']
    if t:                                                                        # its pieces run side by side: the rows (5120 bytes) come last, whichever piece began first
        for last in (0, 1):
            for j in t:
                for o, _, ea, d in j.pieces():
                    if o and (len(d) == 5120) == last: s.put(ea, d, True)
        add('00 after', *full, s.image(C0, 1280, 704))
    with open(out, 'wb') as f:
        f.write(struct.pack('<4sI', b'TMXS', len(entries)))
        for n, w, h, z, d in entries: f.write(struct.pack('<24s4I', n.encode(), w, h, z, len(d)) + d)
    print(out, len(entries), 'entries, not complete:', *missing or ['none'])
if __name__ == '__main__': main(*sys.argv[1:])
