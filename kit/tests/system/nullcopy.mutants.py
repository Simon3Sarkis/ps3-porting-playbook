[
    ('rsx', 'if (method == 0x2328 || method == 0xC40C) copy', 'if (method == 0xC40C) copy', 'nullcopy'),
    ('rsx', 'if (method == 0x2328 || method == 0xC40C) copy', 'if (method == 0x2328) copy', 'nullcopy'),
    ('rsx', 'b + pb * (s32)i, line.data(), row)', 'b + pa * (s32)i, line.data(), row)', 'nullcopy'),
    ('rsx', 'a + pa * (s32)i, line.data(), row)', 'a + pb * (s32)i, line.data(), row)', 'nullcopy'),
    ('rsx', 'lo(clip) + lo(most), x + lo(in)', 'x + lo(in)', 'nullcopy'),
    ('rsx', 'a = s(0xC408) + v * pa + u * bytes;', 'a = s(0xC408);', 'nullcopy'),
]
