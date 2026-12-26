[
    ('services', 'st32(m + get + 4, !have);', 'st32(m + get + 4, have);', 'gamedatacheck'), ('services', 'get + 0x427, dir + "/USRDIR", 1055', 'get + 0x428, dir + "/USRDIR", 1055', 'gamedatacheck'), ('services', 'if (r == 1) return OK;', 'if (r == 1) return 1;', 'gamedatacheck'),
    ('services', 'return have ? OK : GAMEDATA_PARAM; }', 'return OK; }', 'gamedatacheck'), ('services', '{ "PARENTAL_LEVEL", (u32)ld32(m + p + 0xA98) }', '{ "PARENTAL_LEVEL", (u32)ld32(m + p + 0xA94) }', 'gamedatacheck'), ('services', "name.size() > 32 || name.find_first_of", "false && name.find_first_of", 'gamedatacheck'),
    ('services', 'all[k] = { std::string((const char*)&x, 4), 0x04040000 };', 'all[k] = { std::string((const char*)&x, 4), 0x02040000 };', 'gamedatacheck'),
]
