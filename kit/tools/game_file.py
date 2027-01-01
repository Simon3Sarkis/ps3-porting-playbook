"""game.txt: what the kit has to know about a game, in one file that a person can read and change. This is the reader for the scripts; runtime/src/game_file.cpp is the same one for the program.
  python ../kit/tools/game_file.py [check]      in the folder of the game: is game.txt right? Says what the kit understood
  python ../kit/tools/game_file.py made [FOLDER]     writes what the compiler needs of it into build/made (or FOLDER): game_text.cpp, parts.inc, spu_natives.inc, pictures.inc, prepare.txt, launcher_names.h
  python ../kit/tools/game_file.py value SECTION.NAME     one value; `value lists`: the lists for the translators, `value named`: every list that the game names
Every build script does the second one by itself.

A line is `name = value` below a line `[section]`. What stands behind ` ;` is explanation. A name or a section that is not known here is refused with its line, and so is a value of the wrong form;
one that is missing is named with the line of its section. Nothing is guessed. SECTIONS says all there is; both readers have the same table, and tests/game_file compares them.
A list that is named has to be there, else every script stops: a game never goes without one of its lists unnoticed. docs/INTERFACE.md explains every name."""
import re, sys
from pathlib import Path
sys.path.append(str(Path(__file__).resolve().parent / 'spu')); from natives import entries, natives, repairs
# section: (how many: 1 = exactly one, 0 = at most one, + = at least one, * = any number;  has the section a name of its own?;  its names: name -> (1 = needed, 0 = may be missing, * = any number of lines;  form))
SECTIONS = {
 'game': ('1', False, {'title': ('1', 'text'), 'title_id': ('1', 'title_id'), 'program': ('1', 'name'), 'short_name': ('1', 'word'), 'version': ('1', 'word'), 'icon': ('1', 'path'), 'edition': ('1', 'text'), 'edition_short': ('1', 'text'), 'what_to_bring': ('1', 'text'),
          'same_disc': ('*', 'title_id'), 'other_edition': ('*', 'text'), 'sounds_like': ('0', 'small'), 'lost_by_leaving': ('0', 'text'), 'copy_size': ('0', 'text'), 'page': ('0', 'page'), 'careful_waits': ('0', 'yes'), 'profile': ('0', 'list')}),
 'program': ('+', True, {'start': ('1', 'guest'), 'file': ('1', 'exe'), 'sha1': ('1', 'sha1'), 'bytes': ('1', 'number'), 'from': ('1', 'from'), 'or_from': ('0', 'sized'), 'started_by': ('0', 'starter'), 'code': ('1', 'code'), 'spu': ('1', 'exe'), 'hooks': ('0', 'list'), 'patches': ('0', 'list'), 'frame': ('0', 'list')}),
 'system': ('1', False, {'version': ('1', 'version')}),
 'library': ('*', True, {'file': ('1', 'prx'), 'sha1': ('1', 'sha1'), 'bytes': ('1', 'number'), 'from': ('1', 'from'), 'place': ('1', 'hex'), 'imports_from': ('1', 'number')}),
 'data': ('*', True, {'file': ('1', 'path'), 'sha1': ('1', 'sha1'), 'bytes': ('1', 'number'), 'from': ('1', 'from')}),
 'update': ('0', False, {'version': ('1', 'version'), 'must_have': ('*', 'sized'), 'package': ('*', 'package'), 'from_maker': ('*', 'maker')}),
 'extra': ('0', False, {'title': ('1', 'text'), 'about': ('1', 'text'), 'program': ('1', 'word'), 'sha1': ('1', 'sha1'), 'bytes': ('1', 'number'), 'hooks': ('0', 'list'), 'patches': ('0', 'list'), 'natives': ('0', 'list'), 'repairs': ('0', 'list'), 'package': ('*', 'content')}),
 'disc': ('1', False, {'longest_name': ('1', 'number'), 'names': ('0', 'list'), 'sample': ('*', 'sized'), 'split_sample': ('*', 'sized')}),
 'pictures': ('0', False, {'states': ('0', 'list'), 'places': ('0', 'list')}),
 'spu': ('0', False, {'sizes': ('0', 'list'), 'natives': ('0', 'list'), 'repairs': ('0', 'list'), 'not_in_picture': ('0', 'words'), 'policies_apart': ('0', 'yes')}),
 'threads': ('0', False, {'second_cache': ('0', 'words'), 'sound': ('0', 'words')}),
 'folders': ('0', False, {'renamed': ('*', 'renamed')}),
 'start': ('0', False, {'set': ('*', 'variable')}),
}
# A form is taken apart at blanks (only at blanks, not at tabs), and each part has to be right by itself: the program's reader does the same, word for word
def matches(r): r = re.compile(r); return lambda v: r.fullmatch(v) is not None
word = matches(r'[A-Za-z0-9_.\-]+'); number = matches(r'[1-9][0-9]{0,17}'); version = matches(r'[0-9]{2}\.[0-9]{2}'); sha1 = matches(r'[0-9a-f]{40}')
def path(v): return v[:1] not in ('', '/') and v[-1] not in '/. ' and not any(c in '\\:*?"<>|\t' for c in v) and not any(x in ('', '.', '..') for x in v.split('/'))
def split(v): a, _, b = v.partition(' '); return (a, b.lstrip(' ')) if b.strip(' ') else None            # the first word and the rest
def words(v): return [x for x in v.split(' ') if x]
def renamed(v): a, x, b = v.partition(' > '); return (a.rstrip(' '), b.lstrip(' ')) if x and path(a.rstrip(' ')) and path(b.lstrip(' ')) else None
def sized(v): x = split(v); return bool(x) and number(x[0]) and path(x[1])
def starter(v): x = split(v); return bool(x) and re.fullmatch(r'[0-9A-F]{1,8}', x[0]) is not None and path(x[1])
def package(v): x = split(v); y = x and split(x[1]); return bool(y) and version(x[0]) and number(y[0]) and sha1(y[1])
MAKER = 'http://b0.ww.np.dl.playstation.net/'                          # where Sony keeps the updates of its games, and the only place from which a setup may take one
def maker(v): x = split(v); return bool(x) and re.fullmatch(r'[0-9a-f]{64}', x[0]) is not None and x[1].startswith(MAKER) and x[1].endswith('.pkg') and re.fullmatch(r'[A-Za-z0-9_./:\-]+', x[1]) is not None
def variable(v): x = split(v); return bool(x) and re.fullmatch(r'TMX_[A-Z0-9_]+', x[0]) is not None and word(x[1])
def from_(v): x = split(v); return bool(x) and x[0] in ('disc', 'update', 'system') and path(x[1])
CONTENT = re.compile(r'[A-Z]{2}[0-9]{4}-[A-Z]{4}[0-9]{5}_[0-9]{2}-[A-Z0-9]{16}')      # how the console's shop names what it sells
def content(v): x = split(v); return bool(x) and CONTENT.fullmatch(x[0]) is not None
def tight(v): return path(v) and ' ' not in v                         # what stands in a command of the recipe
FORMS = {   # form: (is it right?, what it has to look like, in words for the person who writes the file)
 'page': (lambda v: v.count('/') == 1 and all(map(word, v.split('/'))), 'OWNER/NAME'), 'yes': (lambda v: v == 'yes', 'yes, or no line at all'), 'text': (lambda v: True, 'text'), 'word': (word, 'one word of letters, digits, _ . -'), 'words': (lambda v: all(map(word, words(v))), 'words of letters, digits, _ . -'), 'small': (lambda v: all(map(matches(r'[a-z0-9]+'), words(v))), 'words of small letters and digits'), 'name': (matches(r'[^\\/:*?"<>|]*[^\\/:*?"<>|. ]'), 'a name that a file can have'),
 'content': (content, 'a name of the shop like EP0000-XXXX00000_00-0000000000000000, and what the player calls it'),
 'title_id': (matches(r'[A-Z]{4}[0-9]{5}'), 'four capital letters and five digits'), 'version': (version, 'a version as the console writes it, like 01.23'), 'number': (number, 'a whole number above 0'), 'hex': (matches(r'[0-9A-F]{1,8}'), 'a hexadecimal number of capital letters and digits'),
 'sha1': (sha1, '40 hexadecimal digits in small letters'), 'path': (path, 'a path below the folder of the game with / between the folders'), 'guest': (lambda v: v[0] == '/' and path(v[1:]), 'a path of the console, like /dev_bdvd/...'),
 'list': (tight, 'a path below the folder of the game, without a blank'), 'exe': (lambda v: tight(v) and v.startswith('exe/'), 'a path below exe/, without a blank'), 'prx': (lambda v: tight(v) and v.startswith('exe/') and v.endswith('.prx') and v[-5] != '/', 'a path below exe/ that ends in .prx, without a blank'), 'code': (matches(r'generated/[a-z0-9_]+'), 'generated/ and one name of small letters, digits and _'),
 'sized': (sized, 'a length in bytes and a path'), 'starter': (starter, 'a hexadecimal address of capital letters and digits and a path'), 'package': (package, 'a version, a length in bytes and a SHA-1'), 'maker': (maker, 'a SHA-256 and an address of Sony\'s update server that ends in .pkg'), 'from': (from_, 'disc, update or system, and a path in it'), 'renamed': (lambda v: renamed(v) is not None, 'OLD > NEW'), 'variable': (variable, 'a variable TMX_... and its value, one word'),
}
def last(p): return p.split('/')[-1]
def folder(p): return p.rpartition('/')[0]
def low(t): return ''.join(chr(ord(c) + 32) if 'A' <= c <= 'Z' else c for c in t)      # Windows does not tell large letters from small ones; only A to Z, as in the program's reader
NAME = re.compile(r'[a-z][a-z0-9_]*'); RESERVED = {'tmx', 'std', 'game', 'narrow', 'wide'}
FIRST_IMPORT, LAST_IMPORT = 1000, 2047                                 # numbers of imports: below 1000 those of the program, above those of the libraries

class Wrong(Exception): pass
class Section(dict):
    """The values of one section by name: text, a number, a list of words, a tuple; None if missing, a list for names that may stand more than once. .name: its own name, .line: where it begins"""
    def __getattr__(s, k):
        try: return s[k]
        except KeyError: raise AttributeError(k)
def value_of(form, v):
    if form == 'number': return int(v)
    if form == 'hex': return int(v, 16)
    if form in ('words', 'small'): return words(v)
    if form == 'sized': n, p = split(v); return int(n), p
    if form == 'package': a, x = split(v); n, h = split(x); return a, int(n), h
    if form in ('from', 'variable', 'maker', 'content', 'starter'): return split(v)
    if form == 'renamed': return renamed(v)
    return v
class Game:
    """What stands in a game.txt: .game .system .update .disc .spu .pictures .threads .folders .start are sections (None if they may be missing and are), .programs .libraries .data lists of them"""
    def __init__(s, text, where='game.txt'):
        s.text = text; s.where = where; s.sections = []
        def wrong(n, t): raise Wrong(f'{where}, line {n}: {t}')
        now = None; lines = text.removeprefix('\ufeff').replace('\r\n', '\n').split('\n'); n = 0
        for n, l in enumerate(lines, 1):
            if any(ord(c) < 32 and c != '\t' for c in l): wrong(n, 'a character that is no text')
            l = re.sub(r'(?:^|[ \t]);.*$', '', l).strip(' \t')
            if not l: continue
            if l[0] == '[':
                m = re.fullmatch(r'\[([a-z_0-9]+)(?: +([^\]]*[^\] ]))?\]', l)
                if not m or m[1] not in SECTIONS: wrong(n, f'{l} is not a section. There are: ' + ' '.join(SECTIONS))
                many, named, _ = SECTIONS[m[1]]; name = m[2] or ''
                if named != bool(name): wrong(n, f'[{m[1]}] ' + (f'needs a name: [{m[1]} NAME]' if named else 'has no name of its own'))
                if named and m[1] != 'data' and (not NAME.fullmatch(name) or name in RESERVED): wrong(n, f'{name} cannot be the name of a {m[1]}: small letters, digits and _, and none of {" ".join(sorted(RESERVED))}')
                twin = next((x for x in s.sections if x.kind == m[1] and x.name == name or named and x.name == name), None)
                if twin: wrong(n, f'{l} stands there twice, first in line {twin.line}' if twin.kind == m[1] else f'the name {name} is taken by line {twin.line}')
                now = Section(kind=m[1], name=name, line=n, lines={}); s.sections.append(now); continue
            if '=' not in l: wrong(n, 'neither [section] nor name = value')
            k, v = (x.strip(' \t') for x in l.split('=', 1))
            if now is None: wrong(n, f'{k} stands before the first [section]')
            keys = SECTIONS[now.kind][2]
            if k not in keys: wrong(n, f'{k} is not known in [{now.kind}]. There are: ' + ' '.join(keys))
            many, form = keys[k]
            if not v: wrong(n, f'{k} has no value')
            if not FORMS[form][0](v): wrong(n, f'{k} is not {FORMS[form][1]}: {v}')
            if k in now and many != '*': wrong(n, f'{k} stands there twice, first in line {now.lines[k]}')
            v = value_of(form, v); now.lines.setdefault(k, n)
            if many == '*': now.setdefault(k, []).append(v)
            else: now[k] = v
        end = len(lines) - (lines[-1] == '')
        for kind, (many, _, _) in SECTIONS.items():
            if many in '1+' and not any(x.kind == kind for x in s.sections): wrong(end, f'the file ends, and [{kind}] is missing')
        for x in s.sections:
            for k, (many, form) in SECTIONS[x.kind][2].items():
                if k in x: continue
                if many == '1': wrong(x.line, f'[{x.kind}{" " + x.name if x.name else ""}] lacks {k}')
                x[k] = [] if many == '*' or form in ('words', 'small') else None
        one = lambda kind: next((x for x in s.sections if x.kind == kind), None); all_ = lambda kind: [x for x in s.sections if x.kind == kind]
        s.game, s.system, s.update, s.disc, s.extra = (one(k) for k in ('game', 'system', 'update', 'disc', 'extra')); s.programs, s.libraries, s.data = (all_(k) for k in ('program', 'library', 'data'))
        s.pictures, s.spu, s.threads, s.folders, s.start = (one(k) or Section({'kind': k, 'name': '', 'line': 0, 'lines': {}, **{n: [] if m == '*' or f in ('words', 'small') else None for n, (m, f) in SECTIONS[k][2].items()}}) for k in ('pictures', 'spu', 'threads', 'folders', 'start'))
        for x in s.libraries:
            if not FIRST_IMPORT <= x.imports_from <= LAST_IMPORT: wrong(x.lines['imports_from'], f'imports_from is not a number from {FIRST_IMPORT} to {LAST_IMPORT}: {x.imports_from}')
            if x.place & 0xFFFF or not x.place: wrong(x.lines['place'], f'place is not a multiple of 10000: {x.place:X}')
            for y in s.libraries:
                if y is x: break
                for k in ('imports_from', 'place'):
                    if x[k] == y[k]: wrong(x.lines[k], f'{k} is the same as in line {y.lines[k]}')
            if folder(x.file) != folder(s.libraries[0].file): wrong(x.lines['file'], f'the libraries have to lie in one folder, and the first one lies in {folder(s.libraries[0].file)}')
        for x in s.programs:
            for y in s.programs:
                if y is x: break
                for k in ('file', 'code', 'spu', 'start'):
                    if low(x[k]) == low(y[k]): wrong(x.lines[k], f'{k} is the same as in line {y.lines[k]}')
            for other in ['generated/spu'] + ['generated/' + y.name for y in s.libraries]:
                if x.code == other: wrong(x.lines['code'], f'code is the folder of another part: {other}')
            if s.libraries and low(x.spu) == low(folder(s.libraries[0].file)) + '/spu': wrong(x.lines['spu'], f"spu is the folder for the libraries' programs: {folder(s.libraries[0].file)}/spu")
        seen = []                                                      # one file is one thing
        for x in s.sections:
            for y in seen if x.lines.get('file') else ():
                if low(x.file) == low(y.file): wrong(x.lines['file'], f'file is the same as in line {y.lines["file"]}')
            if x.lines.get('file'): seen.append(x)
        for i, (x, k, n) in enumerate(named := s.named()):             # they lie in one folder in the release (tools/game)
            for y, j, m in named[:i]:
                if low(last(n)) == low(last(m)): wrong(x.lines[k], f'{k} names a list called {last(n)}, as line {y.lines[j]} does: every list needs a name of its own')
        if s.extra:
            x = next((x for x in s.programs if x.name == s.extra.program), None)
            if not x: wrong(s.extra.lines['program'], f'{s.extra.program} is none of the programs')
            if x.bytes == s.extra.bytes: wrong(s.extra.lines['bytes'], f'bytes is the same as in line {x.lines["bytes"]}: the two are told from each other by their length')
        if not s.update:
            for x in (*s.programs, *s.data):
                if x['from'][0] == 'update': wrong(x.lines['from'], 'from names the update, but there is no [update]')
    def plain(s): return [*s.programs, *s.libraries, *s.data]           # everything that is decrypted, in this order
    def named(s): return [(x, k, x[k]) for x in s.sections for k, (_, form) in SECTIONS[x.kind][2].items() if form == 'list' and x.lines.get(k)]      # every list that the game names, as (section, name, path) in the order of the table
    def lists(s):                                                      # those for the translators: they go along with a release
        return [p for x in s.programs for p in (x.hooks, x.patches) if p] + [p for p in (s.spu.sizes, s.spu.natives, s.spu.repairs, s.game.profile) if p] + [s.extra[k] for k in ('hooks', 'patches', 'natives', 'repairs') if s.extra and s.extra[k]]
    def with_extra(s):                                                 # the same game with the version of a program that the player may bring ([extra]) in the place of the disc's: its sum and its lists
        for x in s.programs:
            if x.name == s.extra.program: x.update({k: s.extra[k] for k in ('sha1', 'bytes', 'hooks', 'patches')})
        s.spu.update({k: s.extra[k] for k in ('natives', 'repairs') if s.extra[k]}); return s
    def as_it_lies(s, folder='.'):                                     # which of the two is meant is said by the file itself, everywhere: here, in the launcher and in the game that runs
        f = next((Path(folder) / x.file for x in s.programs if s.extra and x.name == s.extra.program), None); return s.with_extra() if f and f.is_file() and f.stat().st_size == s.extra.bytes else s
    def dump(s):                                                       # what was understood, one line each: the same text from both readers
        o = []
        for x in s.sections:
            o.append(f'[{x.kind}{" " + x.name if x.name else ""}] line {x.line}')
            for k, (many, form) in SECTIONS[x.kind][2].items():
                for v in (x[k] if many == '*' else [x[k]] if x.lines.get(k) else []): o.append(f'  {k} = ' + (f'{v:X}' if form == 'hex' else ' > '.join(v) if form == 'renamed' else ' '.join(map(str, v)) if isinstance(v, (tuple, list)) else str(v)))
        return '\n'.join(o) + '\n'

def schema():                                                          # the table, one line each, for the comparison with the other reader
    return ''.join(f'{k} {many} {int(named)} {n} {m} {f}\n' for k, (many, named, keys) in SECTIONS.items() for n, (m, f) in keys.items())
def load(path):
    p = Path(path)
    if not p.exists(): raise Wrong(f'{p} is not there: it says what game this is (see the README of the kit)')
    try: t = p.read_bytes().decode('utf-8')
    except UnicodeDecodeError as e: raise Wrong(f'{p.name}, line {p.read_bytes()[:e.start].count(b"\n") + 1}: not UTF-8')
    return Game(t, p.name)
def of(folder='.'):
    """The game of this folder; a mistake ends the script with its line."""
    try: return load(Path(folder) / 'game.txt')
    except Wrong as e: sys.exit(str(e))

# ---- what the compiler needs
def write(path, text):                                                 # an equal file keeps its time, so nothing is compiled twice
    b = text.encode('utf8')
    if not path.exists() or path.read_bytes() != b: path.parent.mkdir(parents=True, exist_ok=True); path.write_bytes(b)
def c_text(t): return '"' + ''.join(c if c not in '"\\' and 32 <= ord(c) < 127 else ''.join(f'\\{b:03o}' for b in c.encode('utf8')) for c in t) + '"'
def space_of(program): return f'program_{program.name}'                # the name space of a program behind the first one
def parts_inc(g):                                                       # read twice (launcher/code/parts_all.h): the declarations, then the table
    names = [space_of(x) for x in g.programs[1:]] + [x.name for x in g.libraries]
    o = ['// Made from game.txt by tools/game_file.py: do not change it here. TABLES(name space): the tables of one part; those of the first program lie in tmx itself', '#ifdef TABLES', f'#define TMX_PROGRAMS {len(g.programs)}', *(f'TABLES({n})' for n in names), '#endif',
         '// PROGRAM(name space, name), LIBRARY(name space, name, number of its first import)', '#ifdef PROGRAM']
    o += [f'PROGRAM({"::tmx::" + space_of(x) if k else "::tmx"}, "{x.name}")' for k, x in enumerate(g.programs)] + [f'LIBRARY(::tmx::{x.name}, "{x.name}", {x.imports_from})' for x in g.libraries]
    return '\n'.join(o + ['#endif']) + '\n'
def natives_inc(g, folder):
    both = [p for p in dict.fromkeys((g.spu.natives, g.extra.natives if g.extra else None)) if p]; n = list({x[4]: x for p in both for x in entries(Path(folder) / p) if x[0] not in ('entry', 'closely')}.values()); one = {'loop': lambda f, a, b: f'LOOP({f}, {", ".join([f"V& r{r}" for r in a] + [f"V r{r}" for r in b])})', 'function': lambda f, a, b: f'WHOLE({f})', 'piece': lambda f, a, b: f'PIECE({f}, {", ".join([f"V r{r}" for r in b] + [f"V& r{r}" for r in a])})'}
    return '// Made from the list of native loops and functions of the game by tools/game_file.py: do not change it here. LOOP(function, registers it changes, registers it reads), WHOLE(function), PIECE(function, registers it reads, registers it changes)\n// Who only wants the names defines LOOP alone\n#ifndef WHOLE\n#define WHOLE(name) LOOP(name, )\n#define PIECE(name, ...) LOOP(name, __VA_ARGS__)\n#endif\n' + ''.join(one[k](f, a, b) + '\n' for k, _, _, _, f, a, b, _ in n) + '#undef WHOLE\n#undef PIECE\n'
def count(p): return sum(1 for l in Path(p).read_text('utf8').splitlines() if l.split(';')[0].strip())      # lines of a list that say something
def lists_text(g, folder):                                             # for the line at the start of the log (runtime/src/brings.cpp): the lists of each program
    return [', '.join(f'{count(Path(folder) / x[k])} {k}' if x[k] else f'no {k}' for k in ('hooks', 'patches')) for x in g.programs]
def pictures_inc(g):
    head = '// Made from game.txt by tools/game_file.py: do not change it here. The list of pipelines of the game, for runtime/src/pipes.cpp\n'
    return head + (f'#include "{g.pictures.states}"\n' if g.pictures.states else 'constexpr u32 kStates[1][44] = {};      // game.txt names none: what the game needs is learned while it is played\n') + (f'#include "{g.pictures.places}"\n' if g.pictures.places else 'constexpr ProgramPlace kPlaces[] = { { nullptr, 0 } };      // and no places of programs without a head\n')
def recipe(g, template):
    """launcher/code/prepare.txt with the programs and libraries of the game: a line that names {program} or {library} stands there once for each of them. A list that the game has not falls out with its option."""
    def fill(l, x=None, k=0):
        l = l.replace('{--careful-waits}', ' --careful-waits' if g.game.careful_waits else '').replace('{--profile}', f' -clang:-fprofile-use=tools/game/{Path(g.game.profile).name}' if g.game.profile else '').replace('{--profile-spus}', f' -clang:-fprofile-use=tools/game/{Path(g.game.profile).name}' if g.game.profile and Path(g.game.profile).exists() and b'@narrow@@' in Path(g.game.profile).read_bytes() else '')
        if x is not None:
            l = l.replace('{file}', x.file).replace('{name}', x.name)
            if x.kind == 'library': l = l.replace('{prx}', x.file).replace('{elf}', x.file[:-4] + '.elf').replace('{exports}', x.file[:-4] + '.exports').replace('{place}', f'0x{x.place:08X}').replace('{first}', str(x.imports_from))
            else:
                l = l.replace('{code}', x.code).replace('{spu}', x.spu).replace('{space}', f' --program {space_of(x)}' if k else '')
                for n in ('hooks', 'patches'): l = l.replace('{--' + n + '}', f' --{n} tools/game/{Path(x[n]).name}' if x[n] else '').replace('{' + n + '}', f' tools/game/{Path(x[n]).name}' if x[n] else '')
        for n in ('sizes', 'natives', 'repairs'): v = g.spu[n]; l = l.replace('{--' + n + '}', f' --{n} tools/game/{Path(v).name}' if v else '').replace('{' + n + '}', f' tools/game/{Path(v).name}' if v else '')
        s = f'{Path(g.libraries[0].file).parent.as_posix()}/spu' if g.libraries else ''; l = l.replace('{library spu}', s).replace('{ library spu}', ' ' + s if s else '')
        d = 'exe/spu_files' if g.data else ''; l = l.replace('{data spu}', d).replace('{ data spu}', ' ' + d if d else '').replace('{all data: file}', ' '.join(x.file for x in g.data))
        return l.replace('{all programs: spu}', ' '.join(x.spu for x in g.programs)).replace('{all libraries: elf}', ' '.join(x.file[:-4] + '.elf' for x in g.libraries)).replace('{all libraries: place}', ' '.join(f'{x.name}={x.place:X}' for x in g.libraries)).replace('{--programs}', f' --programs {len(g.programs)}' if len(g.programs) > 1 else '')
    o = []
    for l in template.splitlines():
        if l.startswith('for program | '): o += [fill(l[14:], x, k) for k, x in enumerate(g.programs)]
        elif l.startswith('for library | '): o += [fill(l[14:], x) for x in g.libraries]
        elif l.startswith('if libraries | '): o += [fill(l[15:])] if g.libraries else []
        elif l.startswith('if data | '): o += [fill(l[10:])] if g.data else []
        else: o.append(l if l.startswith(';') else fill(l))
    return '\n'.join(o) + '\n'
def names_h(g):                                                        # for launcher.rc: whole texts, the resource compiler does not join pieces
    v = [int(x) if x.isdigit() else 0 for x in (g.game.version.split('.') + ['0'] * 4)[:4]]; d = lambda k, t: f'#define {k} "{t.replace(chr(34), chr(34) * 2)}"\n'
    return ('// Made from game.txt by tools/game_file.py: do not change it here\n' + f'#define GAME_NUMBERS {",".join(map(str, v))}\n' + d('GAME_TITLE', g.game.title) + d('GAME_PRODUCT', g.game.title + ' (PC port)') + d('GAME_VERSION', g.game.version) + d('GAME_PROGRAM', g.game.program) + d('GAME_PROGRAM_FILE', g.game.program + '.exe') + d('GAME_ICON', g.game.icon) + d('GAME_PAGE', g.game.page or ''))
def disc_names(p):                                                     # [disc] names: "BYTES PATH" for every file of the disc
    v = [l for l in p.read_text('utf8').replace('\r\n', '\n').split('\n') if l]
    for n, l in enumerate(v, 1):
        if not sized(l): sys.exit(f'{p}, line {n}: a length in bytes and a path is needed')
    return v
def frame_lines(p):                                                    # [program] frame: the tables of the program's file (tools/program_frame.py), a line for each. Explanations stay out
    v = [l for l in p.read_text('utf8').replace('\r\n', '\n').split('\n') if l and l[0] != ';']
    if not v or not re.fullmatch(r'elf [0-9a-f]{128}', v[0]) or not all(re.fullmatch(r'piece [0-9a-f]{112}|section [0-9a-f]{128}', l) for l in v[1:]): sys.exit(f'{p} is not what tools/program_frame.py writes')
    return v
def make(folder='.', to=None):
    """Writes all that. Returns the game."""
    folder = Path(folder); to = Path(to) if to else folder / 'build/made'; g = of(folder); kit = Path(__file__).resolve().parents[1]
    for x, k, n in g.named():
        if not (folder / n).is_file(): sys.exit(f'game.txt, line {x.lines[k]}: {k} names {n}, but it is not there')
    write(to / 'game_text.cpp', '// Made from game.txt by tools/game_file.py: do not change it here\nnamespace tmx { extern const char* const kGameText; const char* const kGameText =\n' + '\n'.join('    ' + c_text(l) for l in re.sub(r'(?m)(?:^|[ \t]);.*$', '', g.text.removeprefix('\ufeff').replace('\r\n', '\n')).splitlines(keepends=True)) + ';\nextern const char* const kGameLists[]; const char* const kGameLists[] = { ' + ', '.join(map(c_text, lists_text(g, folder))) + ' };\nextern const char* const kDiscNames; const char* const kDiscNames =' + (''.join('\n    ' + c_text(l + '\n') for l in disc_names(folder / g.disc.names)) if g.disc.names else ' ""') + ';\nextern const char* const kProgramFrames[]; const char* const kProgramFrames[] = {' + ','.join(''.join('\n    ' + c_text(l + '\n') for l in frame_lines(folder / x.frame)) if x.frame else ' ""' for x in g.programs) + ' }; }\n')
    write(to / 'parts.inc', parts_inc(g)); write(to / 'spu_natives.inc', natives_inc(g, folder)); write(to / 'pictures.inc', pictures_inc(g)); write(to / 'launcher_names.h', names_h(g)); write(to / 'prepare.txt', recipe(g, (kit / 'launcher/code/prepare.txt').read_text('utf8')))
    if g.extra: write(to / 'prepare_extra.txt', recipe(of(folder).with_extra(), (kit / 'launcher/code/prepare.txt').read_text('utf8')))      # the recipe for the version of a program that the player may bring
    return g

if __name__ == '__main__':
    import where; a = sys.argv[1:] or ['check']
    if a[0] == 'made' and len(a) < 3: where.enter(); make('.', a[1] if len(a) > 1 else None)
    elif a == ['check']: where.need_game(); sys.stdout.reconfigure(encoding='utf8'); print(of(where.GAME).dump(), end='')
    elif a[0] == 'value' and len(a) == 2:                               # for make_release.ps1: value game.program; value lists: those for the translators; value named: all
        g = of(where.need_game()); sys.stdout.reconfigure(encoding='utf8')
        if a[1] in ('lists', 'named'): [print(n) for n in (g.lists() if a[1] == 'lists' else [n for _, _, n in g.named()])]      # nothing at all if there is none
        else: print(getattr(getattr(g, a[1].split('.')[0]), a[1].split('.')[1]) or '')
    elif a == ['schema']: print(schema(), end='')
    else: sys.exit(__doc__)
