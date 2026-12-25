[  # file, original, mistake, None (the test is one piece)
    ('button_pictures.cpp', '&& speaks_of_it(s) ? said(id) : nullptr;', '&& speaks_of_it(s) ? nullptr : nullptr;', None),
    ('button_pictures.cpp', 'if (lost) t = set_.joins ? kLost[language] : s;', 'if (lost) t = s;', None),
    ('button_pictures.cpp', 'if (lost) t = set_.joins ? kLost[language] : s;', 'if (lost) t = kLost[language];', None),
    ('button_pictures.cpp', 'key_of = tables[a.where][a.scheme];', '(void)a;', None),
    ('button_pictures.cpp', 'if (!std::equal(was.begin(), was.end(), now_table())) version[2]++;', '', None),
    ('button_pictures.cpp', '(!k->key && many < 6)', '(!k->key && many < 0)', None),
    ('button_pictures.cpp', 'cell < PAGE_TRIANGLE ? tables[input::IN_MENU][0] : car_table();', 'tables[input::IN_MENU][0];', None),
    ('button_pictures.cpp', 'k.action[i] = input::prompt_key((input::Target)(input::T_FORWARD + i));', 'k.action[i] = input::prompt_key((input::Target)(input::T_FORWARD + i + 1));', None),
    ('button_texts.h', 'L"Appuyer sur {detonate}\\npour faire sauter"', 'nullptr', None),
    ('button_pictures.cpp', 'auto [i, fresh] = have.try_emplace(', 'have.clear(); auto [i, fresh] = have.try_emplace(', None),
    ('button_pictures.cpp', 'L"TOUCHE BAS", ', '', None),
]
