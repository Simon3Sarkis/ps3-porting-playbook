"""A made-up game for the tests of the easy setup (easy_test.py): programs, a library and a game.txt of our own, so that the sums are right and nothing of a real game is needed.
  python easy_made.py GAME_FOLDER [update | started]      writes game.txt, launcher and src there: build it with launcher/build.py program. With "update" the program comes from the update, as most games have it. With "started" another program of the update starts it and hands the system 16 bytes (started_by), and the second program may lie in a second place (or_from)"""
import hashlib, shutil, struct, sys, zlib
from pathlib import Path
import made_up as m
sha1 = lambda b: hashlib.sha1(b).hexdigest(); KIT = Path(__file__).resolve().parents[2]
def noise(seed, n): r = b''; i = 0; return b''.join(hashlib.sha1(f'{seed} {i}'.encode()).digest() for i in range(n // 20 + 1))[:n]
def write_elf(pieces, sections, entry, gap=0, tail=b'', kind=2, flags=0):      # pieces: (type, flags, place in the file, address, other, bytes, room, step)
    end = max(at + len(b) for _, _, at, _, _, b, _, _ in pieces); so = (end + gap + 7) // 8 * 8 if sections else 0; f = bytearray(max(end, so + 64 * len(sections)))
    for _, _, at, _, _, b, _, _ in pieces: f[at:at + len(b)] = b
    f[:64] = struct.pack('>4s5B7xHHIQQQIHHHHHH', b'\x7fELF', 2, 2, 1, 0x66, 0, kind, 21, 1, entry, 64, so, flags, 64, 56, len(pieces), 64, len(sections), max(0, len(sections) - 1))
    for i, (t, fl, at, va, pa, b, room, step) in enumerate(pieces): f[64 + 56 * i:120 + 56 * i] = struct.pack('>IIQQQQQQ', t, fl, at, va, pa, len(b), room, step)
    for i, s in enumerate(sections): f[so + 64 * i:so + 64 * i + 64] = struct.pack('>IIQQQQIIQQ', *s)
    return bytes(f) + tail
def parts(seed):
    text = bytearray(noise(seed, 0x6000)); data = noise(seed + 'd', 0x1800) + b'\1'; return text, data
def program(seed='one', shift=0, no_sections=False, zeros=0, tail=b'', change=None, more=b''):      # as RPCS3 makes it. shift, no_sections, zeros, tail: as another tool may write the same program. change: a place in the code that is another one; more: data that the disc's has not
    text, data = parts(seed)
    if change is not None: text[change] ^= 0x40
    head = 64 + 56 * 4; text[:head] = bytes(head); data = data + more + bytes(zeros); at = 0x10000 + shift; sections = [] if no_sections else [(0,) * 10, (11, 1, 6, 0x10200, 0x200, 0x5E00, 0, 0, 4, 0), (17, 1, 3, 0x20000, at, 0x1801, 0, 0, 16, 0), (1, 3, 0, 0, at + 0x1801, 0x20, 0, 0, 1, 0)]
    return write_elf([(1, 0x400005, 0, 0x10000, 0x10000, bytes(text), 0x6000, 0x10000), (1, 0x600006, at, 0x20000, 0x20000, data, 0x4000, 0x10000), (1, 4, at + 0x1801, 0, 0, b'', 0, 0x10000), (7, 4, at + 0x100, 0x20100, 0x20100, data[0x100:0x110], 0x40, 8)], sections, 0x20010, tail=tail)
def library(number=0x492000, change=False):                             # with the number of its version in it, as sources.cpp looks for it
    code = bytearray(noise('library', 0x3000))
    for i in range(0, len(code), 4): code[i] = 0x38                     # no instruction that looks like one of the two
    for k in range(5): code[0x400 + 64 * k:0x408 + 64 * k] = struct.pack('>II', 0x3C600000 | number >> 16, 0x60630000 | number & 0xFFFF)
    if change: code[0x2000] ^= 1
    return write_elf([(1, 0x400005, 0x100, 0, 0x2E000, bytes(code), 0x4000, 0x80)], [], 0, kind=0xFFA4, flags=0x1000000)
def debug_self(elf, apart=False, packed=False):                         # the maker's own unencrypted wrapper; apart: without the whole ELF in it
    pn, sn = struct.unpack_from('>H', elf, 56)[0], struct.unpack_from('>H', elf, 60)[0]; so = struct.unpack_from('>Q', elf, 40)[0]; P = [struct.unpack_from('>IIQQQQQQ', elf, 64 + 56 * i) for i in range(pn)]; head = 0x900
    h = bytearray(head); h[0x90:0xD0] = elf[:64]; h[0xD0:0xD0 + 56 * pn] = elf[64:64 + 56 * pn]; body = b''; table = 0x400
    if apart:
        for i, p in enumerate(P): b = elf[p[2]:p[2] + p[5]]; z = zlib.compress(b) if packed and b else b; h[table + 32 * i:table + 32 * i + 32] = struct.pack('>QQIIII', head + len(body), len(z), 2 if packed and b else 1, 0, 0, 0); body += z + bytes(-len(z) % 16)
        at = head + len(body) if sn else 0; body += elf[so:so + 64 * sn]
    else: body = elf; at = head + so if sn else 0
    h[:0x50] = struct.pack('>4sIHHIQQQQQQQQ', b'SCE\0', 2, 0x8000, 1, 0x400, head, len(elf), 3, 0x70, 0x90, 0xD0, at, table); return bytes(h) + body
def locked_self(elf): h = bytearray(debug_self(elf)); h[8:10] = b'\0\x1c'; h[0x80:] = noise('locked', len(h) - 0x80); return bytes(h)      # a made-up one that only says that it is locked
MAIN, SECOND, STARTER = program('one'), program('two'), program('starter'); HANDED = parts('starter')[1][0x40:0x50]; HANDED_AT = 0x20040; LIBRARY = library(); SDAT = b'NPD\0 made up'.ljust(600, b'\1'); OPEN_SDAT = noise('sdat', 500)
USR = 'PS3_GAME/USRDIR/'; DATA = USR + 'settings.sdat'; UPDATE_MAIN = 'USRDIR/EBOOT.BIN'; STARTED_MAIN = 'USRDIR/GAME.SELF'
def disc(main=None, second=None, data=None): return {DATA: OPEN_SDAT if data is None else data, USR + 'EBOOT.BIN': locked_self(MAIN) if main is None else main, USR + 'second.self': locked_self(SECOND) if second is None else second}
def write(folder, update=False, started=False):
    lengths = {f: b for f, b in {**disc(), DATA: SDAT}.items() if started or f != DATA}      # [data]: only the game with a starter has such a file. In its made-up copies it is unlocked, in its lists it is as on the disc
    g = Path(folder); tables = g / 'lists'; tables.mkdir(parents=True, exist_ok=True); sys.path.insert(0, str(KIT / 'tools')); from program_frame import frame
    for n, e in (('main', MAIN), ('second', SECOND)): (tables / f'{n}.frame').write_bytes(('\n'.join(frame(e)) + '\n').encode())
    one = lambda n, e, start, where: f'[program {n}]\nstart = {start}\nfile = exe/game/{("GAME" if started else "EBOOT") if n == "main" else n}.elf\nsha1 = {sha1(e)}\nbytes = {len(e)}\nfrom = {where}\ncode = generated/{n}\nspu = exe/game/{n}_spu\nframe = lists/{n}.frame\n\n'
    t = '[game]\ntitle = Twisted Metal\ntitle_id = BCUS98106\nprogram = Twisted Metal\nshort_name = TwistedMetal\nversion = 0.1.0\nicon = icon/game.ico\nedition = the edition for the USA\nedition_short = US edition\nwhat_to_bring = Your own disc\nother_edition = Twisted Metal\nsounds_like = twistedmetal bcus98106\ncareful_waits = yes\n\n'      # the names of made_up.py
    t += one('main', MAIN, '/dev_hdd0/game/BCUS98106/USRDIR/EBOOT.BIN', f'update {UPDATE_MAIN}') if update and not started else one('main', MAIN, '/dev_hdd0/game/BCUS98106/USRDIR/GAME.SELF', f'update {STARTED_MAIN}\nstarted_by = {HANDED_AT:X} {UPDATE_MAIN}') if started else one('main', MAIN, '/dev_bdvd/PS3_GAME/USRDIR/EBOOT.BIN', f'disc {USR}EBOOT.BIN')
    t += one('second', SECOND, '/dev_bdvd/PS3_GAME/USRDIR/second.self', f'disc {USR}second.self' + (f'\nor_from = {len(locked_self(SECOND))} ORIG/second.self' if started else '')) + f'[system]\nversion = 04.92\n\n[library libsre]\nfile = exe/system/libsre.prx\nsha1 = {sha1(LIBRARY)}\nbytes = {len(LIBRARY)}\nfrom = system sys/external/libsre.sprx\nplace = 2000000\nimports_from = 1000\n\n' + (f'[data settings]\nfile = exe/sdat/settings.sdat.unedat\nsha1 = {sha1(OPEN_SDAT)}\nbytes = {len(OPEN_SDAT)}\nfrom = disc {DATA}\n\n' if started else '')
    (tables / 'disc_names.txt').write_bytes((''.join(f'{len(b)} {f}\n' for f, b in lengths.items()) + f'9869579 {USR}audio/globals/weapons.bnk\n').encode())      # with the lengths of the locked programs, as on the disc
    if update: t += f'[update]\nversion = 01.01\nmust_have = {len(locked_self(MAIN))} {STARTED_MAIN if started else UPDATE_MAIN}\n' + (f'must_have = {len(locked_self(STARTER))} {UPDATE_MAIN}\n' if started else '') + 'package = 01.01 8192 ' + '0' * 40 + '\nfrom_maker = ' + '0' * 64 + ' http://b0.ww.np.dl.playstation.net/tppkg/np/BCUS98106/UP9000-BCUS98106_00-MADEUP0000000101-A0101-V0100-PE.pkg\n\n'
    t += '[disc]\nlongest_name = 60\nnames = lists/disc_names.txt\n' + ''.join(f'sample = {len(b)} {f}\n' for f, b in lengths.items()) + f'sample = 9869579 {USR}audio/globals/weapons.bnk\n\n[spu]\npolicies_apart = yes\n'; (g / 'game.txt').write_text(t, 'utf8', newline='\n')
if __name__ == '__main__': write(sys.argv[1], 'update' in sys.argv[2:] or 'started' in sys.argv[2:], 'started' in sys.argv[2:])
