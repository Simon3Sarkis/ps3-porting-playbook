[
    ('spu_threads', 'if (const u32 gate = gates(ea)) [[unlikely]]', 'if (const u32 gate = 0) [[unlikely]]', 'opengates'),
    ('spu_threads', 'const u32 gate = gates(ea); for (u32 k', 'const u32 gate = 0; for (u32 k', 'opengates'),
    ('spu_threads', 'if ((gate >> at & 1) != k >> 3) continue;', 'if (k >> 3) continue;', 'opengates'),
    ('spu_threads', 'first = _mm_setr_epi32(0, 4, 8, 12); u32 r = 0;', 'first = _mm_setr_epi32(0, 0, 0, 0); u32 r = 0;', 'opengates'),
]
