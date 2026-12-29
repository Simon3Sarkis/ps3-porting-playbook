[
    ('files', 'if (!to_write && game.file) game.file(guest, out);', 'if (game.file) game.file(guest, out);', 'gamefile'),
    ('files', 'if (!game.view || !f.disc || !clean(guest, s))', 'if (!game.view || !f.disc || (s = guest).empty())', 'gameview'),
    ('files', 'if (u64 n = f->more.empty() && !f->view ? 0', 'if (u64 n = f->more.empty() ? 0', 'gameview'),
    ('files', 'want = at < all ? std::min(size, all - at) : 0', 'want = size', 'gameview'),
    ('sync', 'bool job = !A64(2) && game.waits_for_job', 'bool job = game.waits_for_job', 'gamejobs'),
    ('sync', 'if (game.job_left_behind(c, m)) {', 'if (false) {', 'gamejobs'),
    ('rate', 'if (rt::game.code_hook && rt::game.code_hook(c, m, at)) return;', '', 'gamecode'),
]
