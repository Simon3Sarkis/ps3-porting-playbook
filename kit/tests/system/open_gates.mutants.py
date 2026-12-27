[
    ('spu_threads', 'if (!word || !any_gate(ea, k, word)) [[likely]]', 'if (true)', 'opengates'),
    ('spu_threads', 'if (const u32 gate = gates(ea, 128, gate_word(ea))) [[unlikely]] copy_gates_last(ea, from, 128, gate); else', '', 'opengates'),
    ('spu_threads', 'if ((gate >> at & 1) != k >> 3) continue;', 'if (k >> 3) continue;', 'opengates'),
    ('spu_threads', 'l = std::min(k - i, 128 - (ea + i & 127));', 'l = std::min(k - i, 128u);', 'opengates'),
    ('spu_threads', 'gates(ea + i, l, word + i)', 'gates(ea + i, l, word)', 'opengates'),
    ('spu_threads', 'for (u32 i = n; i;) { i -= 16; if (gate', 'for (u32 j = 0; j < n; j += 16) { const u32 i = j; if (gate', 'opengates'),
    ('spu_threads', 'if (!(gate >> (i >> 4) & 1)) _mm_storeu', 'if (true) _mm_storeu', 'opengates'),
    ('spu_threads', 'first = _mm_setr_epi32(0, 4, 8, 12); u32 r = 0;', 'first = _mm_setr_epi32(0, 0, 0, 0); u32 r = 0;', 'opengates'),
    ('gcm', 'return p == 0xFFFF ? 0 : 0x20000000 |', 'return 0x20000000 |', 'opengates'),
]
