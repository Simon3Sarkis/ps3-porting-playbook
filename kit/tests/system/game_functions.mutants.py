[
    ('files', 'if (!to_write && game.file) game.file(guest, out);', 'if (game.file) game.file(guest, out);', 'gamefile'),
    ('sync', 'bool job = !A64(2) && game.waits_for_job', 'bool job = game.waits_for_job', 'gamejobs'),
    ('sync', 'if (game.job_left_behind(c, m)) {', 'if (false) {', 'gamejobs'),
    ('rate', 'if (rt::game.code_hook && rt::game.code_hook(c, m, at)) return;', '', 'gamecode'),
]
