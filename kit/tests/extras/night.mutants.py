[
    ('runtime/src/night_mode.cpp', 'if (peak * g > CEILING * 0.985f) g = CEILING * 0.985f / peak;', ''),
    ('runtime/src/night_mode.cpp', 'const float old = late[(size_t)next * n + c] * smooth;', 'const float old = now * smooth;'),
    ('runtime/src/night_mode.cpp', 'std::pow(10.0f, 14 / 20.0f / 48000)', 'std::pow(10.0f, 400 / 20.0f / 48000)'),
    ('runtime/src/night_mode.cpp', 'if (!std::isfinite(x[c])) x[c] = 0; ', ''),
    ('runtime/src/night_mode.cpp', 'if (!n || (!on && wet == 0)) { channels_ = 0; return; }', 'if (!n) return;'),
    ('runtime/src/night_mode.cpp', 'if (!on && wet == 0) { channels_ = 0; return; }                               // off', 'if (false) return;                               // off'),
    ('runtime/src/night_mode.cpp', 'if (filled < AHEAD) filled++; else wet =', 'wet ='),
    ('runtime/src/night_mode.cpp', '/ 960, 0.0f', '/ 4, 0.0f'),
    ('runtime/src/night_mode.cpp', 'RATIO = 3', 'RATIO = 1.5f'),
    ('runtime/src/night_mode.cpp', 'smooth = (float)(sum / AHEAD);', 'smooth = slow;'),
    ('runtime/src/night_mode.cpp', 'c < n; c++) { if (!std', 'c < 2; c++) { if (!std'),
    ('runtime/src/night_mode.cpp', 'held = 7200', 'held = 0'),
]
