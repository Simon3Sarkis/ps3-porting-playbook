[
    ('rate', 'rt::rate_turn(); blend_done(m);', 'blend_done(m);', 'live'),
    ('rate', 'ask_text = text; ask_there = true; }', 'ask_text = text; ask_there = true; rate_set(text); }', 'live'),
    ('rate', 'if (vsync >= 0) ask_vsync = vsync;', '', 'live'),
    ('rate', 't.swap(ask_text); ask_there = false;', 't.swap(ask_text);', 'live'),
]
