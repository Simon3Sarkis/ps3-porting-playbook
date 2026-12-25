[
    ('gcm', 'if (is && micros() - since > 100000) sleep_micros(1000);', '', 'longpicture'),
    ('gcm', 'if (is && micros() - since > 100000) sleep_micros(1000);', 'if (is) sleep_micros(1000);', 'longpicture'),
    ('gcm', 'if (is && micros() - since > 100000) sleep_micros(1000);', 'if (micros() - since > 100000) sleep_micros(1000);', 'longpicture'),
    ('gcm', 'if (x) since = now; else', 'if (!since) since = now; else', 'longpicture'),
]
