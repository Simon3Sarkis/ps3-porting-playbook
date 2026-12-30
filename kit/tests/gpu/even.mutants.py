[  # file, what stands there, the mistake, the test. Nothing here changes what the card is told, only when
    ('rate.cpp', 'if (rest > .0008) sleep_micros((u64)(rest * 1e6) - 700); while ((double)micros() / 1e6 < at) _mm_pause();', '(void)rest;', 'even'),      # never kept
    ('rate.cpp', 'const double dearest = std::min(s[have / 2] + step, most * step)', 'const double dearest = 1', 'even'),     # the price has no end
    ('rate.cpp', 'delay = std::max(want, delay - .00002)', 'delay = delay', 'even'),                                          # the delay never goes back
    ('rate.cpp', 'if (step_now != step) { *this = {}; step = step_now; }', 'step = step_now;', 'even'),                       # another limit, the old times
    ('rate.cpp', 'else if (even_good && late > 16) even_good = false;', '', 'even'),                                          # pictures wait although the PC is too slow
    ('rate.cpp', 'static bool even_wanted() {', 'static bool even_wanted() { return false;', 'even'),                          # the setting does nothing
    ('surfaces.cpp', 'static std::mutex& chain_guard() { return show_queue ? chain_lock : queue_lock; }', 'static std::mutex& chain_guard() { return queue_lock; }', 'even'),      # whoever sends waits for whoever shows
    ('surfaces.cpp', 'if (h.most > 0) hold_even(h.moment, h.most); else if (!h.most) hold_picture(h.moment);', '', 'even'),                # shown as soon as it is ready
    ('rate.cpp', 'if (n) even_flip(waits, due - step, step);', 'if (true) even_flip(waits, due - step, step);', 'even'),      # pictures are kept without a limit
    ('surfaces.cpp', 'const bool apart = device.settings.vsync && sync_apart', 'const bool apart = false && sync_apart', 'even'),      # whoever records waits for the screen
]
