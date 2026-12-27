"""Does the instruction test notice mistakes? Each mutant is one deliberate error in ppu.h or in the generated code.

usage: python mutate.py        after run.py has passed once. Lists the mutants that nobody noticed.
"""
import concurrent.futures as cf, subprocess, sys
from pathlib import Path
# (where, old, new): h = runtime/include/tmx/ppu.h, g = generated test code
MUTANTS = [
    ('h', 'c.ca = x < 0 && (x & ((1u << n) - 1)); return', 'c.ca = x < 0; return'),
    ('h', 'if (n > 31) { c.ca = x < 0; return (u64)(s64)(x >> 31); }', 'n &= 31;'),
    ('h', 'c.ca = _addcarry_u64(in, a, b, &s)', 'c.ca = _addcarry_u64(0, a, b, &s)'),
    ('h', 'return y | y << 32; }', 'return y; }'),
    ('h', 'r = fmas_slow(a, b, k);', ';'),
    ('h', 'return x != x ? x : fneg(x); }', 'return x; }'),
    ('h', 'return a >= 0.0 ? t : e; }', 'return a > 0.0 ? t : e; }'),
    ('h', 'if (i == INT32_MIN && x > 0) i = INT32_MAX;', ';'),
    ('h', 'if (i == INT64_MIN && x > 0) i = INT64_MAX;', ';'),
    ('h', 'return n & 32 ? 0 : (u32)a << (n & 31); }', 'return (u32)a << (n & 31); }'),
    ('h', 'return n & 64 ? 0 : a >> (n & 63); }', 'return a >> (n & 63); }'),
    ('h', 'c.cr[f * 4 + 3] = a != a || b != b; }', 'c.cr[f * 4 + 3] = 0; }'),
    ('h', 'if (e < 874) return s;', 'if (e < 897) return s;'),
    ('h', '[[unlikely]] return x << 1 ? widen_slow(x) : u2d((u64)x << 32);', '[[unlikely]] return (f64)u2f(x);'),
    ('h', '_mm_set1_epi8((char)(31 - (ea & 15)))', '_mm_set1_epi8((char)(30 - (ea & 15)))'),
    ('h', 'return ea & 15 ? bytes_right(ldv(m, ea), 16 - (ea & 15)) : _mm_setzero_si128(); }', 'return bytes_right(ldv(m, ea), (16 - (ea & 15)) & 15); }'),
    ('h', '_mm_slli_epi16(k, 3));', '_mm_slli_epi16(k, 2));'),
    ('h', 'c.cr[24] = k == 0xFFFF;', 'c.cr[24] = k != 0;'),
    ('h', 'return vi(_mm_xor_ps(_mm_fmsub_ps(vf(a), vf(k), vf(b)), _mm_set1_ps(-0.0f))); }', 'return vi(_mm_fnmadd_ps(vf(a), vf(k), vf(b))); }'),
    ('h', 'return vi(_mm_fmadd_ps(vf(a), vf(k), vf(b))); }', 'return vi(_mm_add_ps(_mm_mul_ps(vf(a), vf(k)), vf(b))); }'),
    ('h', 'r = _mm_and_ps(_mm_max_ps(x, y), _mm_max_ps(y, x));', 'r = _mm_max_ps(x, y);'),
    ('h', 'return vi(_mm_or_ps(_mm_min_ps(x, y), _mm_min_ps(y, x)));', 'return vi(_mm_min_ps(x, y));'),
    ('h', 'return _mm_and_si128(i, vi(_mm_cmpord_ps(x, x)));', 'return i;'),
    ('h', 'vi(_mm_cmpge_ps(x, _mm_set1_ps(4294967296.0f)))', '_mm_setzero_si128()'),
    ('h', '0x1F80 | 0x8000 | 0x0040', '0x1F80'),
    ('h', 'z[p * words] = is_signed ? (u32)sat32(s) : satu32(s);', 'z[p * words] = (u32)s;'),
    ('h', 'cr_set(c, 0, false, false, ok); }', 'cr_set(c, 0, false, false, true); }'),
    ('h', 'st32(m + (ea & ~3u), b[3 - (ea >> 2 & 3)]); }', 'st32(m + (ea & ~3u), b[ea >> 2 & 3]); }'),
    ('g', '_mm_unpackhi_epi32', '_mm_unpacklo_epi32'), ('g', '_mm_alignr_epi8(c.v[1]', '_mm_alignr_epi8(c.v[2]'),
    ('g', '& ~127u', '& ~63u'), ('g', ' ^ 1)', ')'), ('g', '__umulh', '(u64)__mulh'), ('g', 'cmp_u(c, ', 'cmp_s(c, '),
    ('g', '(tmx::s64)(tmx::s8)', '(tmx::u8)'), ('g', 'single(', '('), ('g', '~c.r[', 'c.r['), ('g', 'bias32', ''),
    ('h', 'return _mm_srav_epi32(', 'return _mm_srlv_epi32('),
    ('g', ' << 24;', ';'), ('g', ' >> 24);', ');'), ('g', 'c.r[0] = ld32(m + (tmx::u32)(e + 4))', 'c.r[1] = ld32(m + (tmx::u32)(e + 4))'),      # lswi, stswi
    ('h', 'return u2d((u64)(s64)i);', 'return u2d(0xFFF8000000000000ull | (u32)i);'), ('h', 'x > -0x1p-126f ? 0.0f : x)', 'x > -0x1p-126f ? x : x)'),      # the words made in run.py: these are noticed with every game
    ('h', 'm[ea] = b[15 - (ea & 15)]', 'm[ea] = b[ea & 15]'), ('h', 'b[7 - (ea >> 1 & 7)]', 'b[ea >> 1 & 7]'),
    ('h', 'memcpy(m + ea, b, 16 - (ea & 15)); }', 'memcpy(m + ea, b, 15 - (ea & 15)); }'), ('h', 'memcpy(m + (ea & ~15u), b + 16 - n, n); }', 'memcpy(m + (ea & ~15u), b, n); }'),
    ('h', '_mm_cvtsi32_si128(64 - n)', '_mm_cvtsi32_si128(63 - n)'), ('h', '_mm_cmpnge_ps(x, n)', '_mm_cmplt_ps(x, n)'), ('h', '_mm_min_epu16(b, k), _mm_min_epu16(a, k)', 'b, a'),
    ('h', '_mm_mullo_epi32(_mm_and_si128(a, k), _mm_and_si128(b, k))', '_mm_mullo_epi32(_mm_and_si128(a, k), b)'), ('g', 'msum<tmx::u16', 'msum<tmx::s16'), ('g', '_mm_madd_epi16(', '_mm_mullo_epi16('),
    ('g', '_mm_cvtepi8_epi16', '_mm_cvtepu8_epi16'), ('g', '_byteswap_uint64(ld64(', '(ld64('),
]

def apply(n, header, generated):
    w, old, new = MUTANTS[n]; s = header if w == 'h' else generated
    if old not in s: sys.exit(f'mutant {n}: "{old}" is not there')
    return (s.replace(old, new), generated) if w == 'h' else (header, s.replace(old, new))

def one(n):
    r = subprocess.run([sys.executable, Path(__file__).with_name('run.py'), '--mutant', str(n), '--jobs', '2', '--per-form', '8', '--cases', '14'], capture_output=True, text=True)
    forms = sorted({l.split('|')[0].split()[5] for l in r.stdout.splitlines() if l.startswith('FAIL')}); return n, forms, (r.stderr or '')[-300:]

if __name__ == '__main__':
    missed = 0
    with cf.ThreadPoolExecutor(13) as ex:
        for n, forms, err in ex.map(one, range(len(MUTANTS))):
            if not forms: missed += 1; print('NOT NOTICED', MUTANTS[n], err)
            else: print(f'{n:3} noticed by', ' '.join(forms)[:110])
    print(f'{len(MUTANTS) - missed} of {len(MUTANTS)} mistakes noticed'); sys.exit(missed > 0)
