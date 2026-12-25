"""Makes what the source needs for the other versions of the game (1.00: the disc without its update; 1.01, 1.02, 1.04, 1.05: with an older one) out of what it has for 1.06:
  python tools/version/make.py V106.elf FOLDER 1.00=V100.elf 1.01=.. 1.02=.. 1.04=.. 1.05=.. [--check]
Writes tools/ppu/patches_100.txt .. patches_105.txt and runtime/src/places.h. FOLDER: for its own files (they hold parts of the game: never give them away). Needs build/tools/ppu.exe. --check writes nothing and says whether all files are what would be written.
A row of places.h that nothing names any more is not dropped silently: the program stops and says which (KEEP, --drop).
After every change of patches.txt, of hooks.h or of an address in runtime/src: run this, read what it lists, and where a place is wrong or missing write it into HAND, NONE or DATA below. README.txt: how sure the places are and how that was measured."""
import collections, os, re, subprocess, sys
import numpy as np
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent)); import match; from image import Image, starts_of; from find import ROOT, judge, patches, used, Data, target, reached
CLANG = r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin\clang-cl.exe'; VARS = r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
VERSIONS = ('1.00', '1.01', '1.02', '1.04', '1.05')
# By version. NONE: what it does not have. HAND, DATA: places found by looking at both programs beside each other, because something around them was written anew. FIELD: places in the game's structures that moved
NONE = { '1.00': {0x7D920:'the smoothing is new in 1.06, the car camera of 1.00 has none here',0x322A10:'the smoothing is new in 1.06',0x45767C:'the function (game room) is new in 1.06',0x48AAA0:'no waiting of 500 for a ping in 1.00',0xD06E18:'one page less at the start: the third logo came later',0x483D60:'the same'},
    '1.01': {0x45767C:'the function (game room) is new in 1.04',0x48AAA0:'no waiting of 500 for a ping in 1.01'}, '1.02': {0x45767C:'the function (game room) is new in 1.04'} }
HAND = { '1.00': {0x2DE610:0x2D468C,0x34F98C:0x344000,0x3521C4:0x34625C,0x1BD134:0x1BC0EC,0x2EF998:0x2E55CC,0x2EF8B0:0x2E5710,0x337BA4:0x32C8D0,0x348420:0x33C9B8,0x216FB4:0x213A28}, '1.01': {0x1BD134:0x1BD464}, '1.02': {0x1BD134:0x1BD59C}, '1.04': {0x1BD134:0x1BD91C}, '1.05': {0x1BD134:0x1BCACC} }
DATA = { '1.00': {0xD06E98:0xCEF410,0xD06790:0xCEED88,0xD06810:0xCEEE08,0xD07118:0xCEF690,0xD07218:0xCEF790,0xD08E38:0xCF1318,0xD09B38:0xCF1FF8,0xD09C38:0xCF20F8,0xCFDC08:0xCE65B8,0xCFE868:0xCE7200,0xFE2F30:0xFD31D0,0x194CA00:0x1911180,0x1970000:0x1934780,0x195C0B0:0x1920830,0x195C2B0:0x1920A30} }
KEEP = ['1966DBC']                                                     # rows of places.h that nothing in runtime/src names: the number of things in the list 1966DC0, tests/distance reads it
FIELD = {'CAR': [15368, 16880, 19680, 19824, 31540, 43584, 56764, 60056], 'PLAYER': [36500, 38172, 38180, 38224], 'MENUS': [15140]}      # their places in the other versions are what the partners of the instructions that use them say
TOP = '''// Made by tools/version/make.py. Every address of the game that the runtime uses: its name in the source is the address in update 1.06, beside it the ones in 1.00 (the disc without the update), 1.01, 1.02, 1.04 and 1.05.
// AT(0x17DFD70) is the address in the program that runs; an address that is not in the list does not compile. place_of() is for tables. CAR(0x4CE0), PLAYER(0x8E94), MENUS(15140): places in the game's structures that moved.
#pragma once
#include <cstdint>
#include <string>
#include <type_traits>
namespace tmx { struct SpuProgram; }
namespace tmx::rt {
struct Place { uint32_t name, at[5]; };
constexpr Place kPlaces[] = {
'''
LOW = '''};
constexpr uint32_t kPlaceCount = sizeof kPlaces / sizeof *kPlaces; struct PlaceNow { uint32_t at[kPlaceCount]; }; consteval PlaceNow names() { PlaceNow n{}; for (uint32_t i = 0; i < kPlaceCount; i++) n.at[i] = kPlaces[i].name; return n; }
inline constinit PlaceNow place_now = names(); inline constinit bool first_version = false; inline constinit int version = -1;      // version: the column, -1 = 1.06; first_version: 1.00, which has no update. What holds for the program that runs. Before places_for() it is 1.06, so a test that takes one file of the runtime needs nothing else
constexpr uint32_t place_index(uint32_t name) { uint32_t a = 0, b = kPlaceCount; while (a < b) { uint32_t k = (a + b) / 2; if (kPlaces[k].name < name) a = k + 1; else b = k; } return a < kPlaceCount && kPlaces[a].name == name ? a : ~0u; }
consteval uint32_t known_place(uint32_t name) { uint32_t i = place_index(name); if (i == ~0u) throw "not in the list: run tools/version/make.py"; return i; }
inline uint32_t place_of(uint32_t name) { uint32_t i = place_index(name); return i == ~0u ? name : place_now.at[i]; }
struct Moved { uint32_t name, at[5]; }; struct Word { uint32_t name, is[6]; };
''', '''template <uint32_t N> consteval uint32_t moved(const Moved (&t)[N], uint32_t name) { for (uint32_t i = 0; i < N; i++) if (t[i].name == name) return i; throw "not in the list"; }
consteval uint32_t known_word(uint32_t name) { for (uint32_t i = 0; i < sizeof kWords / sizeof *kWords; i++) if (kWords[i].name == name) return i; throw "not in the list: run tools/version/make.py"; }
struct GameVersion { uint32_t entry; const char *name, *folder; uint32_t spu_back; };      // spu_back: how much lower the block with the programs of the SPUs lies
const GameVersion& game_version();
bool places_for(uint32_t entry);                                       // which version this program is, by where it begins; false: none that is known
extern std::string program_file;                                       // the decrypted program that was loaded
uint32_t spu_place(const SpuProgram& p);                               // where the image of an SPU program stands: the block with them is the same in all versions, it only lies elsewhere
}
#define AT(x) (::tmx::rt::place_now.at[::std::integral_constant<uint32_t, ::tmx::rt::known_place(x)>::value])
#define FIELD_(t, x) (::tmx::rt::version < 0 ? (uint32_t)(x) : ::tmx::rt::t[::std::integral_constant<uint32_t, ::tmx::rt::moved(::tmx::rt::t, x)>::value].at[::tmx::rt::version])
#define WORD(x) (::tmx::rt::kWords[::std::integral_constant<uint32_t, ::tmx::rt::known_word(x)>::value].is[::tmx::rt::version + 1])      // the instruction that stands at this place in the version that runs: looked at before something is changed there
#define CAR(x) FIELD_(kCAR, x)
#define PLAYER_(x) FIELD_(kPLAYER, x)
#define MENUS(x) FIELD_(kMENUS, x)
'''
def matched(new, old, work):                                           # both programs translated without changes (that finds their functions), then every instruction of 1.06 with its place in 1.00
    work = Path(work).resolve(); work.mkdir(parents=True, exist_ok=True); ppu = os.environ.get('TMX_PPU') or ROOT / 'build/tools/ppu.exe'; im = []
    r = subprocess.run(f'"{VARS}" >nul && "{CLANG}" -nologo -O2 -LD "{ROOT / "tools/version/align.cpp"}" -Fe:align.dll -Fo:align.obj', shell=True, cwd=work, capture_output=True, text=True)
    if r.returncode: sys.exit(r.stdout + r.stderr)
    match.library(work / 'align.dll')
    for name, elf in (('new', new), ('old', old)):
        first = Image(elf, []); start = first.word(first.entry); (work / 'plain.txt').write_text('%08X hook =%08X\n' % (start, start))      # without the hooks of 1.06, which are no functions in 1.00
        r = subprocess.run([str(ppu), str(Path(elf).resolve()), str(work / name), '--patches', str(work / 'plain.txt')], capture_output=True, text=True); im.append(None if r.returncode else Image(elf, starts_of(work / name)))
        if r.returncode: sys.exit(r.stdout + r.stderr)
    if im[0].entry != 0xF13170: sys.exit('the first program has to be that of 1.06')
    return match.Match(*im, say=lambda x: None)
def rule(old, new, r): return r[:2] + str(target(new)) if r[0] in '*^~/#' and target(old) == int(r[2:]) != target(new) else r      # the same rule for the register that holds the value in 1.00
def fields(m):                                                         # (halves of data addresses do not count; what lies further away than 256 bytes is another thing with the same number) {structure: {place in 1.06: place in the other version}}
    A, B = m.A, m.B; w = A.w.astype(np.int64); op = w >> 26; ra = w >> 16 & 31; ok = ((((op >= 32) & (op <= 55)) | (op == 14) | (op == 58) | (op == 62)) & ~np.isin(ra, (0, 1, 2, 13)) | (op == 24) | (op == 14) & (ra == 0)) & (m.to > 0) & ~np.isin(np.arange(len(w)), [(i - A.text) // 4 for i in reached(A)]); low = np.where((op == 58) | (op == 62), w & 0xFFFC, w & 0xFFFF); r = {}; bad = []
    for k, names in FIELD.items():
        for f in names:
            c = collections.Counter(int(B.w[(int(m.to[i]) - B.text) // 4]) & (0xFFFC if op[i] in (58, 62) else 0xFFFF) for i in np.flatnonzero(ok & (low == f & 0xFFFF))); c = collections.Counter({x: k for x, k in c.items() if abs(x - (f & 0xFFFF)) < 256}); (top, n), t = (c.most_common(1) or [(0, 0)])[0], sum(c.values())
            r.setdefault(k, {})[f] = top | f & ~0xFFFF
            if n < .75 * t or t < 3: bad.append(f'field {k} {f:X} -> {top:X}: only {n} of {t} instructions say so')
    return r, bad
def words(): return sorted({ int(x, 16) for p in sorted((ROOT / 'runtime/src').glob('*.cpp')) for x in re.findall(r'\bWORD\(0x([0-9A-Fa-f]+)\)', p.read_text('utf8')) })
def make(m, v):
    A, B = m.A, m.B; D = Data(m); names = set(); c = collections.Counter(); look = []; starts = set(B.starts.tolist()); lines = []; hooks = []; none, hand, data = (x.get(v, {}) for x in (NONE, HAND, DATA))
    for a, old, new, group, why in patches():
        assert A.at(a) == old, f'{a:X} is not {old:08X} in 1.06'
        if new in ('first', 'instead') and a not in none: names.add(a)
        if a in none: lines.append('; %08X has no place in %s: %s' % (a, v, none[a])); c['lines without a place'] += 1; continue
        b, s, how = (hand[a], 'by hand', '') if a in hand else judge(m, a); c['lines ' + s] += 1
        if not b: look.append(f'{a:X} {why}: {how}'); continue
        if s == 'C': look.append(f'{a:X} -> {b:X} {why[:60]}: {how}')
        if re.fullmatch('[0-9A-F]{8}', new) and B.at(b) != old: look.append(f'{a:X} -> {b:X}: a fixed new word for another old one')
        lines.append('%08X %08X %-8s %s =%08X %s' % (b, B.at(b), rule(old, B.at(b), new), group, a, why))
    for a in (int(x, 16) for x in re.findall(r'0x00([0-9A-F]{6})\b', (ROOT / 'tools/ppu/hooks.h').read_text('utf8'))):
        b, s, how = judge(m, a); names.add(a); c['hooks ' + s] += 1; hooks.append('%08X hook =%08X' % (b, a))
        if b not in starts: look.append(f'hook {a:X}: {how}')
    names |= {a for a, w in used().items() if not all(note for _, _, note in w)} | { int(x, 16) for x in KEEP }; place = {}
    for a in sorted(names):
        if a in none: place[a] = 0; continue                           # no line of this version's list calls it
        b, s, how = (hand[a], 'by hand', '') if a in hand else (data[a], 'by hand', '') if a in data else judge(m, a) if a < A.text_end else D.look(a); place[a] = b; c['places ' + s] += 1
        if s in 'C-': look.append(f'place {a:X} -> {b:X}: {how}')
    f, bad = fields(m); look += bad; W = {a: (A.at(a), B.at(place.get(a) or judge(m, a)[0])) for a in words()}; up = spu_block(A) - spu_block(B)
    head = f'; Made by tools/version/make.py from patches.txt: the same changes for the game in version {v}. Do not write in here.\n; ADDRESS OLD NEW GROUP =NAME ; ...    NAME: the address in 1.06, by which the runtime knows the place (code_hook). ADDRESS hook =NAME: a function that the runtime may take over (hooks.h)\n'
    return head + '\n'.join(hooks) + '\n\n' + '\n'.join(lines) + '\n', dict(place=place, fields=f, words=W, entry=B.entry, up=up), c, look
def spu_block(im): return next(s[0] + i - s[1] for i in [im.b.index(b'JOBCRT Ver13') - 0x30] for s in im.segs if s[1] <= i < s[1] + s[2])      # where the first job of the SPUs lies
def table(R):                                                          # places.h out of all versions
    row = lambda a, x: '{ 0x%X, { %s } }' % (a, ', '.join('0x%X' % y for y in x)); V = [R[v] for v in VERSIONS]; names = sorted(set().union(*(r['place'] for r in V))); L = [row(a, [r['place'].get(a, 0) for r in V]) for a in names]
    h = TOP + ''.join('    ' + ', '.join(L[i:i + 4]) + ',\n' for i in range(0, len(L), 4)) + LOW[0]
    h += ''.join('constexpr Moved k%s[] = { %s };\n' % (k, ', '.join(row(f, [r['fields'][k][f] for r in V]) for f in names_)) for k, names_ in FIELD.items())
    h += 'constexpr Word kWords[] = { %s };\n' % ', '.join(row(a, [V[0]['words'][a][0]] + [r['words'][a][1] for r in V]) for a in V[0]['words'])
    games = ''.join(', { 0x%X, "%s", "v%s", 0x%X }' % (R[v]['entry'], v, v.replace('.', ''), R[v]['up']) for v in VERSIONS); a = 'const GameVersion& game_version();'; assert LOW[1].count(a) == 1
    return h + LOW[1].replace(a, 'constexpr GameVersion kVersions[] = { { 0xF13170, "1.06", "v106", 0 }' + games + ' };      // the column of a version is its number here less one\n' + a)
def wanted():                                                          # every name that places.h gets: what the changed places call, hooks.h, and every address in runtime/src
    return { a for a, _, new, _, _ in patches() if new in ('first', 'instead') } | { int(x, 16) for x in re.findall(r'0x00([0-9A-F]{6})\b', (ROOT / 'tools/ppu/hooks.h').read_text('utf8')) } | { a for a, w in used().items() if not all(note for _, _, note in w) }
def lost(text, names):                                                 # rows of places.h as it is that this program would not write again
    return sorted({ int(x, 16) for x in re.findall(r'\{ 0x([0-9A-F]+), \{', text.split('kPlaceCount')[0]) } - set(names))
if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8'); check = '--check' in sys.argv; drop = '--drop' in sys.argv; a = [x for x in sys.argv[1:] if '=' not in x and x not in ('--check', '--drop')]; elf = dict(x.split('=', 1) for x in sys.argv[1:] if '=' in x); bad = 0; R = {}; files = {}
    if len(a) != 2 or set(elf) != set(VERSIONS): sys.exit(__doc__)
    if (gone := lost((ROOT / 'runtime/src/places.h').read_text('utf8'), wanted() | { int(x, 16) for x in KEEP })) and not drop:      # before the long work
        sys.exit('STOPPED, nothing written: places.h has rows that would get lost: ' + ' '.join('0x%X' % x for x in gone) + '.\nNothing in runtime/src, patches.txt or hooks.h names these addresses (a part or a test may have brought the row along).\nStill needed: write the address into KEEP in this file. Not needed any more: call again with --drop.')
    for v in VERSIONS:
        m = matched(a[0], elf[v], Path(a[1]) / v); text, R[v], c, look = make(m, v); files[f'tools/ppu/patches_{v.replace(".", "")}.txt'] = text; print(f'== {v}: instructions of 1.06 with a place: {100 * (m.to > 0).mean():.1f} %;', ', '.join(f'{k}: {n}' for k, n in sorted(c.items())), f'; {len(look)} to look at'); print('\n'.join(look), flush=True)
    files['runtime/src/places.h'] = table(R)
    for f, text in files.items():
        p = ROOT / f; same = p.exists() and p.read_bytes() == text.encode('utf8'); bad += not same; print(f, 'as it is' if same else 'DIFFERS' if check else 'written')
        if not same and not check: p.write_bytes(text.encode('utf8'))
    sys.exit(check and bad != 0)
