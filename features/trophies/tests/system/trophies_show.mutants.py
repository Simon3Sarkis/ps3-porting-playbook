[
    ('trophies', "t.hidden && !t.when, {}, {}, t.when >", "false, {}, {}, t.when >", 'trophies_show'),
    ('trophies', "top ? std::vector<u32>{ id, platinum } : std::vector<u32>{ id }", "std::vector<u32>{ id }", 'trophies_show'),
    ('trophies', "if (t.when) return ALREADY_UNLOCKED;\n    t.when", "\n    t.when", 'trophies_show'),
    ('trophies', "return { w.first.empty() ? t.name : w.first, w.second.empty() ? t.detail : w.second };", "return { t.name, t.detail };", 'trophies_show'),
    ('player', "r.left + aside, r.top, number", "r.left, r.top, number", 'trophies_show'),
    ('player', "if (!n.card) note(n.text, n.colour); else {", "if (true) note(n.text, n.colour); else {", 'trophies_show'),
    ('trophies', "at.QuadPart = (LONGLONG)i->second.first;", "at.QuadPart = 0;", 'trophies_show'),
]
