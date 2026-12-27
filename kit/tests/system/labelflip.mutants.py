[
    ('gcm', 'if (onward) { get = onward;', 'if (false) { get = onward;', 'labelflip'),
    ('gcm', '{ if (at == rd(control)) return 0; _ReadWriteBarrier();', '{ _ReadWriteBarrier();', 'labelflip'),
    ('gcm', '(h & 3) == 1 ? h & 0xFFFFFFFC : at; return to == at', 'at; return to == at', 'labelflip'),
    ('gcm', 'at == 0xE920 || at == 0xE924 ? jump_behind', 'at == 0xE920 ? jump_behind', 'labelflip'),
    ('gcm', 'at == 0xE920 || at == 0xE924 ? jump_behind', 'at == 0xE924 ? jump_behind', 'labelflip'),
]
