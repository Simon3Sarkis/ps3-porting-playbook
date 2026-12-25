import sys; from pathlib import Path; sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/spu'))
import translate as T, isa
o=[]
for k in range(2048):
    i=isa.decode(k<<21 | 3<<14 | 2<<7 | 1); m=0       # distinct numbers for the fields; RRR: t is k & 127
    if i:
        rrr=k>>7 in isa.RRR; f={'a':'a','b':'b','k':'c','t':'t'}
        for x in T.USES.get(i.op) or T.SIG.get(i.op,''):
            if x in 'abkt': m|={'t':1,'a':2,'b':4,'k':8}[x]
        if i.op in T.SETS: m|=16
        if rrr: m|=32
        if i.op in ('brsl','brasl','bisl'): m|=64
        if i.op in T.IND: m|=128
    o.append(m)
print('static const unsigned char kUses[2048] = {'+','.join(map(str,o))+'};')
