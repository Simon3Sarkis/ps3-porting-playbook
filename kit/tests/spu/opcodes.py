"""Compares tools/spu/isa.py with the opcode numbers of the Linux kernel's SPU table (arch/powerpc/xmon/spu-insns.h, v6.6):
name, first 11 bits, format, number of immediate bits where there are any. python tests/spu/opcodes.py"""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/spu')); import isa
KERNEL = '''br:190:RI16 brsl:198:RI16 bra:180:RI16 brasl:188:RI16 fsmbi:194:RI16 lqa:184:RI16 lqr:19c:RI16 stop:0:RR stopd:140:RR lnop:1:RR sync:2:RR dsync:3:RR mfspr:c:RR rdch:d:RR rchcnt:f:RR hbra:80:LBT hbrr:90:LBT
brz:100:RI16 brnz:108:RI16 brhz:110:RI16 brhnz:118:RI16 stqa:104:RI16 stqr:11c:RI16 mtspr:10c:RR wrch:10d:RR lqd:1a0:RI10 bi:1a8:RR bisl:1a9:RR iret:1aa:RR bisled:1ab:RR hbr:1ac:LBTI frest:1b8:RR frsqest:1b9:RR fsm:1b4:RR fsmh:1b5:RR fsmb:1b6:RR
gb:1b0:RR gbh:1b1:RR gbb:1b2:RR cbd:1f4:RI7 chd:1f5:RI7 cwd:1f6:RI7 cdd:1f7:RI7 rotqbii:1f8:RI7 rotqbyi:1fc:RI7 rotqmbii:1f9:RI7 rotqmbyi:1fd:RI7 shlqbii:1fb:RI7 shlqbyi:1ff:RI7 stqd:120:RI10 bihnz:12b:RR bihz:12a:RR binz:129:RR biz:128:RR
cbx:1d4:RR chx:1d5:RR cwx:1d6:RR cdx:1d7:RR lqx:1c4:RR rotqbi:1d8:RR rotqmbi:1d9:RR shlqbi:1db:RR rotqby:1dc:RR rotqmby:1dd:RR shlqby:1df:RR rotqbybi:1cc:RR rotqmbybi:1cd:RR shlqbybi:1cf:RR stqx:144:RR shufb:580:RRR il:204:RI16 ilh:20c:RI16 ilhu:208:RI16
ila:210:RI18 nop:201:RR iohl:304:RI16 andbi:b0:RI10 andhi:a8:RI10 andi:a0:RI10 orbi:30:RI10 orhi:28:RI10 ori:20:RI10 orx:1f0:RR xorbi:230:RI10 xorhi:228:RI10 xori:220:RI10 ahi:e8:RI10 ai:e0:RI10 sfhi:68:RI10 sfi:60:RI10 cgtbi:270:RI10 cgthi:268:RI10
cgti:260:RI10 clgtbi:2f0:RI10 clgthi:2e8:RI10 clgti:2e0:RI10 ceqbi:3f0:RI10 ceqhi:3e8:RI10 ceqi:3e0:RI10 hgti:278:RI10 hlgti:2f8:RI10 heqi:3f8:RI10 mpyi:3a0:RI10 mpyui:3a8:RI10 cflts:3b0:RI8 cfltu:3b2:RI8 csflt:3b4:RI8 cuflt:3b6:RI8 fesd:3b8:RR frds:3b9:RR
fscrrd:398:RR fscrwr:3ba:RR clz:2a5:RR cntb:2b4:RR xsbh:2b6:RR xshw:2ae:RR xswd:2a6:RR roti:78:RI7 rotmi:79:RI7 rotmai:7a:RI7 shli:7b:RI7 rothi:7c:RI7 rothmi:7d:RI7 rotmahi:7e:RI7 shlhi:7f:RI7 a:c0:RR ah:c8:RR sf:40:RR sfh:48:RR cgt:240:RR cgtb:250:RR
cgth:248:RR clgt:2c0:RR clgtb:2d0:RR clgth:2c8:RR ceq:3c0:RR ceqb:3d0:RR ceqh:3c8:RR hgt:258:RR hlgt:2d8:RR heq:3d8:RR fceq:3c2:RR fcmeq:3ca:RR fcgt:2c2:RR fcmgt:2ca:RR and:c1:RR nand:c9:RR or:41:RR nor:49:RR xor:241:RR eqv:249:RR andc:2c1:RR orc:2c9:RR
absdb:53:RR avgb:d3:RR sumb:253:RR dfa:2cc:RR dfm:2ce:RR dfs:2cd:RR fa:2c4:RR fm:2c6:RR fs:2c5:RR mpy:3c4:RR mpyh:3c5:RR mpyhh:3c6:RR mpyhhu:3ce:RR mpys:3c7:RR mpyu:3cc:RR fi:3d4:RR rot:58:RR rotm:59:RR rotma:5a:RR shl:5b:RR roth:5c:RR rothm:5d:RR
rotmah:5e:RR shlh:5f:RR mpyhha:346:RR mpyhhau:34e:RR dfma:35c:RR dfms:35d:RR dfnms:35e:RR dfnma:35f:RR fma:700:RRR fms:780:RRR fnms:680:RRR mpya:600:RRR selb:400:RRR addx:340:RR cg:c2:RR cgx:342:RR sfx:341:RR bg:42:RR bgx:343:RR'''
theirs = {n: (int(o, 16), f) for n, o, f in (x.split(':') for x in KERNEL.split())}; mine = {}
for t, n, f in ((isa.RR, 11, 'RR'), (isa.RI7, 11, 'RI7'), (isa.RI8, 10, 'RI8'), (isa.RI16, 9, 'RI16'), (isa.RI10, 8, 'RI10'), (isa.RI18, 7, 'RI18'), (isa.RRR, 4, 'RRR')):
    for k, v in t.items(): mine[v] = (k << (11 - n), f)
same = lambda a, b: a and b and a[0] == b[0] and (a[1] == b[1] or b[1][:3] == 'LBT')   # branch hints have a format of their own there
bad = [(n, mine.get(n), theirs.get(n)) for n in sorted(set(mine) | set(theirs)) if not same(mine.get(n), theirs.get(n))]
print(f'{len(theirs)} instructions compared, {len(bad)} differences', bad); sys.exit(bool(bad))
