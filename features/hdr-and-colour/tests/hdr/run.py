"""HDR and colours:  python tests/hdr/run.py [--mutate]                                  without a graphics card and without the game, a few seconds
                      python tests/hdr/run.py --scenes MOVIE.exe CLIPS OUT [NAME ..]      recorded moving scenes on the card (tests/upscale/movie.cpp; the recordings are the game's data and are never delivered). Start it through slot.py
--mutate plants the mistakes below one at a time in a copy; each has to be noticed."""
import os, shutil, struct, subprocess, sys, zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
T = Path(__file__).resolve().parent; P = T.parents[1]; R = P / 'runtime/src'; O = Path(os.environ.get('TMX_TEST_OUT', P / 'build/tests/hdr')); CL = r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin\clang-cl.exe'
MUTANTS = [('colour.h', 'if (p.at != &Colour::exposure) v /= 100;', ''), ('colour.h', 'if (std::abs(v) > p.most) return false;', ''), ('colour.h', 'c = store.taken ? store.other : store.own;', 'c = store.own;'), ('colour.h', 'colour::store.taken = c != nullptr;', 'colour::store.taken = true;'), ('colour.h', '/ y;      // warm', ';      // warm'), ('colour.h', '0.25f * std::clamp(c.highlights', '0.9f * std::clamp(c.highlights'), ('colour.h', '0.6f * std::clamp(c.shadows', '1.4f * std::clamp(c.shadows'), ('colour.h', 'below(1) * (1 + g * c * (p - 1))', 'below(1) * 1.1f * (1 + g * c * (p - 1))'),
    ('colour.h', 'n.photo |= x != 0;', ';'), ('hdr.h', 'd.peak >= 100 ?', 'd.peak >= 1 ?'), ('hdr.h', 'return p > 0 ? p : peak_first();', 'return peak_first();'), ('hdr.h', 'std::atomic<bool> on{ false }', 'std::atomic<bool> on{ true }'), ('hdr.h', 'Shine{ 1.6f, 0.75f, 0.25f, 2.2f }', 'Shine{ 0.2f, 0.75f, 0.25f, 2.2f }'), ('hdr.h', 'number(wish.scene, 80, 500)', 'number(wish.scene, 0, 500)'),
    ('hdr.h', '(d.known ? !d.on : asks)', '(d.known && !d.on)'), ('hdr.h', '!wanted || (d.known', 'false || (d.known'), ('hdr.h', 'for (int space : { kHdr10, kScrgb })', 'for (int space : { kScrgb, kHdr10 })'),
    ('hdr.cpp', 'if (!d.known) return {};', ''), ('hdr.cpp', 'return d.able ? ', 'return !d.able ? '), ('hdr.h', 'refused == d.number + 1', 'refused != 0'), ('hdr.h', 'refused == d.number + 1', 'refused == d.number'), ('hdr.cpp', 'if (refused_by(d)) return driver;', ''), ('hdr.cpp', 'if (!offered) return', 'if (false) return'), ('hdr.cpp', '{ 9, 16, 0, 1 }', '{ 1, 13, 0, 1 }'), ('hdr.cpp', 'm > knee) {', 'm > 1e9f) {'), ('hdr.cpp', 'big(d, a2 << 16 | a1);', 'big(d, a1 << 16 | a2);'), ('hdr.cpp', '0.329283f * g', '0.0f * g'), ('hdr.cpp', '(u8)(y + 1 == h && i + n == row)', '(u8)0')]
def pq(n): m = max(n, 0) ** 0.1593017578125 / 10000 ** 0.1593017578125; return ((0.8359375 + 18.8515625 * m) / (1 + 18.6875 * m)) ** 78.84375
def look_at_file(f):                                                    # the PNG by other code: parts, sums, colours. Returns what is wrong
    d = f.read_bytes(); at = 8; parts = {}; body = b''
    if d[:8] != b'\x89PNG\r\n\x1a\n': return 'no PNG'
    while at < len(d):
        n, = struct.unpack_from('>I', d, at); name = d[at + 4:at + 8]; x = d[at + 8:at + 8 + n]
        if zlib.crc32(name + x) != struct.unpack_from('>I', d, at + 8 + n)[0]: return f'the sum of {name} is wrong'
        if name == b'IDAT': body += x
        parts[name] = x; at += 12 + n
    if parts.get(b'cICP') != bytes((9, 16, 0, 1)): return 'it does not say BT.2020 and PQ'
    w, h, bits, kind = struct.unpack_from('>IIBB', parts[b'IHDR'])
    if (w, h, bits, kind) != (67, 9, 16, 2) or b'IEND' not in parts: return 'size or kind'
    try: raw = zlib.decompress(body)
    except zlib.error as e: return str(e)
    if len(raw) != h * (1 + w * 6): return 'length'
    row = struct.unpack_from(f'>{w * 3}H', raw, 1 + 4 * (1 + w * 6)); knee = 500
    for x in range(64):
        n = (x / 16) ** 2.2 * 200; n = n if n <= knee else knee + (1000 - knee) * (1 - 2.718281828 ** (-(n - knee) / (1000 - knee))); want = pq(n) * 65535
        if any(abs(c - want) > 90 for c in row[x * 3:x * 3 + 3]): return f'grey {x}: {row[x * 3:x * 3 + 3]}, should be {want:.0f}'
    M = ((.627404, .329283, .043313), (.069097, .919540, .011362), (.016391, .088013, .895595))
    for c in range(3):
        for k in range(3):
            want = pq(200 * M[k][c]) * 65535
            if abs(row[(64 + c) * 3 + k] - want) > 120: return f'colour {c}: {row[(64 + c) * 3:(64 + c) * 3 + 3]}'
    return ''
def once(src, out):
    out.mkdir(parents=True, exist_ok=True); r = subprocess.run([CL, '-nologo', '-std:c++20', '-O1', '-EHsc', '-W0', '-D_CRT_SECURE_NO_WARNINGS', '-DNOMINMAX', f'-I{src}', T / 'hdr_test.cpp', src / 'hdr.cpp', f'-Fo{out}\\', f'-Fe{out / "hdr_test.exe"}', '-link', 'user32.lib'], capture_output=True, text=True, errors='replace')
    if r.returncode: return 'does not compile', r.stdout[:1500]
    f = out / 'hdr_test.png'; f.unlink(missing_ok=True); r = subprocess.run([out / 'hdr_test.exe', out], capture_output=True, text=True, timeout=60); e = look_at_file(f) if f.exists() else 'no file'; return (r.returncode or 1 if r.returncode or e else 0), r.stdout.strip() + (f'\nWRONG the file: {e}' if e else '\nthe file is right, read by other code')
def main():
    c, t = once(R, O); print(t)
    if c or '--mutate' not in sys.argv: return bool(c)
    def plant(i):
        f, a, b = MUTANTS[i]; d = O / f'm{i}'; s = d / 'src'; shutil.rmtree(d, ignore_errors=True); s.mkdir(parents=True); [shutil.copy(R / x, s) for x in ('colour.h', 'hdr.h', 'hdr.cpp')]; x = (s / f).read_text(encoding='utf8')
        if x.count(a) != 1: return f'mistake {i} does not fit: {a}'
        (s / f).write_text(x.replace(a, b), encoding='utf8'); c, t = once(s, d); return f'mistake {i} does not compile: {t}' if c == 'does not compile' else None if c else f'NOT NOTICED: {f}: {a} -> {b}'
    with ThreadPoolExecutor(2) as p: left = [x for x in p.map(plant, range(len(MUTANTS))) if x]
    print('\n'.join(left)); print(f'{len(MUTANTS) - len(left)} of {len(MUTANTS)} planted mistakes noticed'); return bool(left)
if __name__ == '__main__':
    if '--scenes' in sys.argv: sys.argv.remove('--scenes'); sys.path.insert(0, str(T)); import scenes; sys.exit(scenes.main(sys.argv[1:]))
    sys.exit(main())
