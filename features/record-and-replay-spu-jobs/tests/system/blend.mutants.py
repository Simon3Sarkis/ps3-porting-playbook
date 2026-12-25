[
    ('rate', 'while (ldv32(m + port) != pushed) {', 'while (false) {', 'blend'),
    ('rate', 'while (ldv32(m + port) != pushed) {', 'while ((s32)(ldv32(m + port) - before) < 0) {', 'blend'),
    ('rate', 'while (ldv32(m + port) != pushed) {', 'while (ldv32(m + port) < pushed) {', 'blend'),
    ('rate', 'patience = 1000000; before = pushed;', 'patience = 10000; before = pushed;', 'blend'),
    ('rate', 'patience = 2000; before = pushed; return;', 'before = pushed; return;', 'blend'),
    ('rate', 'patience = 1000000; before = pushed;', 'before = pushed;', 'blend'),
    ('rate', 'stopped = true; rt::log("car', 'rt::log("car', 'blend'),
    ('rate', 'if (u32 e = ldv32(m + queue + 0xF00)) {', 'if (u32 e = 0) {', 'blend'),
    ('rate', 'c.r[4] += 0x800; return;', 'return;', 'blend'),
    ('rate', 'if (!queue || !port || stopped) return;', 'if (stopped) return;', 'blend'),
    ('rate', 'ld32(m + AT(0x17DFD44))', 'ld32(m + 0x17DFD44)', 'blend'), ('rate', 'ld32(m + AT(0x17DFD48))', 'ld32(m + 0x17DFD48)', 'blend'),
]
