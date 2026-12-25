"""Follows the code of every extracted SPU program and counts what the translator must handle: python tools/spu/census.py exe/game/spu"""
import collections, json, struct, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent)); from isa import *
D = Path(sys.argv[1]); total = collections.Counter(); words = 0; where = {}; ind = []; odd = []; channels = collections.Counter()
for p in json.load(open(D / 'index.json'))['programs']:
    b = (D / p['image']).read_bytes(); mem = {}
    if p['kind'] in ('elf', 'module'):
        parts = [(l['at'], b[l['file']:l['file'] + l['bytes']]) for l in p['loads'] if l['code']]; start = [p['entry']]
    else: base = 0xA00 if p['kind'] == 'policy' else 0; parts = [(base, b)]; start = [base]
    for at, x in parts:
        for k in range(0, len(x) & ~3, 4): mem[at + k] = struct.unpack_from('>I', x, k)[0]
    seen = set(); todo = list(start); bad = 0; lone = 0
    def follow(todo):
        global words
        n = 0
        while todo:
            pc = todo.pop()
            while pc not in seen:
                if pc not in mem: odd.append((p['image'], hex(pc), 'outside')); break
                i = decode(mem[pc]); seen.add(pc)
                if i is None: odd.append((p['image'], hex(pc), f'{mem[pc]:08X}')); break
                total[i.op] += 1; n += 1; where.setdefault(i.op, (p['image'], hex(pc)))
                if i.op in ('rdch', 'wrch', 'rchcnt'): channels[i.op, i.a] += 1
                if i.op in BRANCH: todo.append(target(pc, i))
                if i.op in ('bi', 'biz', 'binz', 'bihz', 'bihnz', 'bisl', 'bisled') and i.a != 0: ind.append((p['image'], hex(pc), i.op))
                if i.op in ('br', 'bra', 'bi', 'iret', 'stop'): break
                pc += 4
        return n
    n = follow(todo); first = n
    # functions reached only through pointers: a prologue that stores the link register, right after something that ends a function
    for a in sorted(mem):
        i = decode(mem[a])
        if a not in seen and i and i.op == 'stqd' and i.t == 0 and i.a == 1 and i.i == 1: n += follow([a]); lone += 1
    p2 = sum(1 for a in mem if a not in seen and decode(mem[a]) and mem[a] == 0x35000000)
    words += n; print(f"{p['image']:26} from entry {first:6}, with {lone:3} more prologues {n:6} of {len(mem):6} words, returns never reached {p2}")
print(f'{words:,} instructions, {len(total)} different; {len(ind)} indirect branches', collections.Counter(x[2] for x in ind)); print('not decodable or outside:', len(odd), odd[:12])
print(' '.join(f'{k}:{v}' for k, v in total.most_common())); print('channels', {f'{k[0]} {k[1]}': v for k, v in sorted(channels.items())})
