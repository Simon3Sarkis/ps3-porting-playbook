[
    ('runtime/src/pause_self.cpp', 'if (who >= 0) return -1;', ''),
    ('runtime/src/pause_self.cpp', 'if (!pause_host.paused()) pause_host.start();', 'pause_host.start();'),
    ('runtime/src/pause_self.cpp', 'if (!allowed || input::works_behind())', 'if (!allowed)'),
    ('runtime/src/pause_self.cpp', 'if (!allowed || input::works_behind())', 'if (input::works_behind())'),
    ('runtime/src/pause_self.cpp', 'if (wanted()) holds = true; ', 'holds = true; Sleep(2000);'),
    ('runtime/src/pause_self.cpp', 'sound_paused = false; WaitFor', 'WaitFor'),
    ('runtime/src/pause_self.cpp', 'micros() - from < 1000000', 'micros() - from < 10'),
    ('runtime/src/pause_self.cpp', '{ allowed = x; SetEvent(news()); }', '{ (void)x; }'),
    ('runtime/src/pause_self.cpp', 'times >= 2;', 'times >= 1;'),
    ('runtime/src/pause_self.cpp', 'now - moved > 200000 ? 1 : times + 1', 'times + 1'),
    ('runtime/src/pause_self.cpp', 'if (holds) input::forget(), holds = false', 'if (holds) holds = false'),
]
