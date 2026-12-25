"""python tools/spu/sizes.py OUT.json FILE...: from the lines `size;program;address;register;2^e:count ...` of a build with TMX_SPU_COUNT (how large the largest lane of an operand
was, or of the result: register 128) the limits the translator takes for granted. They decide how fast the code is, never what it computes: every value is still looked at."""
import collections, json, sys
CLASSES = (14, 28, 42, 64, 100, 128); SUM = 100
def main():
    out, *files = sys.argv[1:]; H = collections.defaultdict(collections.Counter); R = {}
    for f in files:
        for l in open(f):
            if l.startswith('size;'):
                _, p, a, r, h = l.strip().split(';')
                for x in h.split(): e, n = x.split(':'); H[p, a, r][int(e)] += int(n)
    for (p, a, r), h in sorted(H.items()):
        n = sum(h.values()); q = R.setdefault(p, {'limits': {}, 'rare': []}); over = lambda e: sum(c for x, c in h.items() if x > e)
        if r == '128':                                                      # the result: 127 is what the translator takes without a line here
            e = next((k for k in (*CLASSES[:-1], 127) if over(min(k - 5, 121)) * 3000 <= n), 999)
            if e != 127: q['limits'][f'{a}:{r}'] = e
            continue
        if over(128) * 50 > n and over(128) > 2: q['rare'].append(a) if a not in q['rare'] else None; continue
        e = next((k for k in CLASSES if over(k - 5) * 3000 <= n), 128)
        q['limits'][f'{a}:{r}'] = e
    json.dump(R, open(out, 'w'), separators=(',', ':'), sort_keys=True); print(len(H), 'operands,', sum(len(q['rare']) for q in R.values()), 'rare', collections.Counter(e for q in R.values() for e in q['limits'].values()))
if __name__ == '__main__': main()
