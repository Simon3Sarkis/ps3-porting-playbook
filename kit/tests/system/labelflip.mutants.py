[
    ('gcm', 'if (onward) { stepped(get, onward', 'if (false) { stepped(get, onward', 'labelflip'),
    ('gcm', '{ if (at == rd(control)) return 0; _ReadWriteBarrier();', '{ _ReadWriteBarrier();', 'labelflip'),
    ('gcm', '(h & 3) == 1 ? h & 0xFFFFFFFC : at; return to == at', 'at; return to == at', 'labelflip'),
    ('gcm', 'at == 0xE920 || at == 0xE924 ? get == flip_at', 'at == 0xE920 ? get == flip_at', 'labelflip'),
    ('gcm', 'at == 0xE920 || at == 0xE924 ? get == flip_at', 'at == 0xE924 ? get == flip_at', 'labelflip'),
    ('gcm', 'if (tells_game(at, n - i, step)) jump_behind_label', 'if (false) jump_behind_label', 'labelflip'),
    ('gcm', '{ 0x50u, 0x6Cu, 0x104u,', '{ 0x50u, 0x104u,', 'labelflip'),
]
