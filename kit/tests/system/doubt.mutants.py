[
    ('gcm', 'if (ahead) ahead--; gpu::memory_doubt(); }', 'if (ahead) ahead--; }', 'doubt'),
    ('gcm', 'if (ahead) ahead--; gpu::memory_doubt(); }', 'gpu::memory_doubt(); }', 'doubt'),
    ('gcm', 'if (ahead) ahead--; else if (shelf) {', 'if (shelf) {', 'doubt'),
    ('gcm', 'if (to == at) break; at = to; }', 'if (to == at) to += 4; at = to; }', 'doubt'),
    ('gcm', 'back = at + 4; at = h & 0xFFFFFFFC; } else if ((h & 0xFFFF0003)', 'at += 4; } else if ((h & 0xFFFF0003)', 'doubt'),
    ('gcm', 'if (!back) break; at = back; back = 0; }', 'break; }', 'doubt'),
    ('gcm', 'for (; at != put && n < 1u << 18; n++) {', 'for (; at != rd(control) + 0x40 && n < 1u << 18; n++) {', 'doubt'),
]
