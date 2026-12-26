[
    ('gcm', 'if (u32 f = user_handler) interrupt(f, x); break;', 'if (u32 f = user_handler) guest_call(t.cpu, f, { x }); break;', 'chipevents'), ('gcm', 'if (u32 f = flip_handler) interrupt(f, 1);', '', 'chipevents'), ('gcm', 'run = ea_of_io[p] == 0xFFFF ? run + 1 : 0;', 'run = 1;', 'chipevents'),
    ('audio', '(p.position + 1) % p.blocks', 'p.position % p.blocks', 'addsound'), ('audio', 'stf(g + a, ldf(g + a) + ldf(', 'stf(g + a, ldf(', 'addsound'),
]
