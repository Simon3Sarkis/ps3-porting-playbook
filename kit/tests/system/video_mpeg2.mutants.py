[
    ('video', 'o[x * 2] = a[x]; o[x * 2 + 1] = b[x];', 'o[x * 2] = b[x]; o[x * 2 + 1] = a[x];', 'mademovie'),
    ('video', 'if (old) mpeg2.flush(); else avc.flush(); width = height = 0;', 'if (old) mpeg2.flush(); else avc.flush();', 'mademovie'),
    ('video', 'm[a + 18] = q.type;', 'm[a + 18] = q.structure;', 'mademovie'),
    ('video', 'if (old) mpeg2.drain(made); else', 'if (old) ; else', 'mademovie'),
    ('mpeg2', 'else held = true; }', 'else give(now); }', 'mademovie'),
    ('mpeg2', 'if (held) give(after); held = false; before = after;', 'held = false; before = after;', 'mademovie'),
    ('video', 'next->described = true; ', '', 'mademovie'),
    ('video', 'v->item + v->described++ % READY_PICTURES * (ITEM + MPEG2_INFO)', 'v->item', 'mademovie'),
]
