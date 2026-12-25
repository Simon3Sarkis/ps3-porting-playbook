[
    # making and giving back
    ('core', 'if (A(1) > raw_spus) raw_spus = A(1); return OK;', 'raw_spus = A(1); return OK;', 'rawspu'), ('core', 'if (A(1) > raw_spus) raw_spus = A(1); return OK;', 'return OK;', 'rawspu'),
    ('spu_threads', 'if (n >= raw_spus || k == RAW_COUNT) {', 'if (k == RAW_COUNT) {', 'rawspu'), ('spu_threads', 'while (k < RAW_COUNT && raws[k].made) k++;', 'k = n;', 'rawspu'),
    ('spu_threads', 'VirtualFree(g + RAW_AT + k * RAW_STEP, LS, MEM_DECOMMIT);', '', 'rawspu'), ('spu_threads', 'if (r.runs) return EBUSY_;', '', 'rawspu'), ('spu_threads', 'if (!r.made) return ESRCH_;', '', 'rawspu'),
    ('spu_threads', 'if (!A(0)) return EFAULT_; if (A(1)) stop(', 'if (A(1)) stop(', 'rawspu'), ('spu_threads', 'if (A(1)) stop("a raw SPU with attributes', 'if (false) stop("a raw SPU with attributes', 'rawstops'),
    # start and stop
    ('spu_threads', 't.dying = true; poke(t); raw_ends(r);', 't.dying = true; raw_ends(r);', 'rawspu'), ('spu_threads', 't.dying = true; poke(t); raw_ends(r);', 'poke(t); raw_ends(r);', 'rawrestart'),
    ('spu_threads', 'if (WaitForSingleObject(t.host, raw_wait) != WAIT_OBJECT_0) stop(', 'if (false) stop(', 'rawrestart'), ('spu_threads', 'WaitForSingleObject(t.host, raw_wait)', 'WaitForSingleObject(t.host, INFINITE)', 'rawstops'),
    ('spu_threads', 't.c.until = nullptr; t.c.nested', 't.c.nested', 'rawrestart'),
    ('spu_threads', 'if (t.raw) { t.raw->runs = false; return; }', 'if (t.raw) return;', 'rawspu'),
    ('spu_threads', 'raw_ends(r); r.has_npc = false; fresh(t);', 'raw_ends(r); r.has_npc = false;', 'rawrestart'), ('spu_threads', 'raw_ends(r); r.has_npc = false; fresh(t);', 'raw_ends(r); fresh(t);', 'rawstops'),
    ('spu_threads', 'raw_ends(r); r.has_npc = false; fresh(t);', 'raw_ends(r); r.has_npc = false; { Shared s(t); t.in.clear(); } fresh(t);', 'rawspu'), ('spu_threads', 'raw_ends(r); r.has_npc = false; fresh(t);', 'raw_ends(r); r.has_npc = false; memset(t.ls, 0, LS); fresh(t);', 'rawspu'),
    ('spu_threads', 'if (r.runs) stop("%s is started while it runs", t.name);', '', 'rawstops'), ('spu_threads', 'if (!r.has_npc) stop(', 'if (false) stop(', 'rawstops'), ('spu_threads', 'if (x > 1) stop(', 'if (false) stop(', 'rawstops'),
    ('spu_threads', 'if (r.runs) stop("%s gets an address', 'if (false) stop("%s gets an address', 'rawstops'), ('spu_threads', 'if (x & 3 || x >= LS) stop(', 'if (x >= LS) stop(', 'rawstops'), ('spu_threads', 'if (x & 3 || x >= LS) stop(', 'if (x & 3) stop(', 'rawstops'),
    # copies, and which program is there
    ('spu_threads', 'code_arrives(t, r.lsa, r.eal, n); copy(t.ls + r.lsa, g + r.eal, n);', 'copy(t.ls + r.lsa, g + r.eal, n);', 'rawspu'), ('spu_threads', 'code_arrives(t, r.lsa, r.eal, n); copy(t.ls + r.lsa, g + r.eal, n);', 'copy(t.ls + r.lsa, g + r.eal, n); code_arrives(t, r.lsa + 16, r.eal, n);', 'rawspu'),
    ('spu_threads', 'x != 0x40) stop(', 'false) stop(', 'rawstops'), ('spu_threads', 'if (r.runs) stop("%s: a copy by the PPU', 'if (false) stop("%s: a copy by the PPU', 'rawstops'), ('spu_threads', 'if (!n || n > 0x4000 || (n | r.lsa', 'if (n > 0x4000 || (n | r.lsa', 'rawstops'),
    ('spu_threads', '|| n > 0x4000 || (n | r.lsa | r.eal) & 15', '|| (n | r.lsa | r.eal) & 15', 'rawstops'), ('spu_threads', '(n | r.lsa | r.eal) & 15', '(n | r.lsa) & 15', 'rawstops'), ('spu_threads', '(n | r.lsa | r.eal) & 15', '(n | r.eal) & 15', 'rawstops'), ('spu_threads', '(n | r.lsa | r.eal) & 15', '(r.lsa | r.eal) & 15', 'rawstops'),
    ('spu_threads', '|| r.lsa + n > LS ||', '||', 'rawstops'), ('spu_threads', '|| r.eah || tag > 31', '|| tag > 31', 'rawstops'), ('spu_threads', '|| tag > 31 ||', '||', 'rawstops'), ('spu_threads', '|| !readable(r.eal, n))', ')', 'rawstops'),
    ('spu_threads', 'case 0x43014: return 0; case 0x4322C: return r.mask;', 'case 0x43014: return 2; case 0x4322C: return r.mask;', 'rawspu'), ('spu_threads', 'case 0x43014: return 0; case 0x4322C: return r.mask;', 'case 0x43014: return 0; case 0x4322C: return 0;', 'rawspu'),
    ('spu_threads', 'raw_code(t); t.entry = r.npc;', 't.entry = r.npc;', 'rawspu'), ('spu_threads', 'spu_overwritten(t.c, k, low, high); }', 'spu_overwritten(t.c, k, 0, LS); }', 'rawspu'), ('spu_threads', 'r.eal, n); if (!r.pieces++) {', 'r.eal, n); r.pieces = 0; if (!r.pieces++) {', 'rawstops'),
    # the mailboxes
    ('spu_threads', 'if (full) t.in.back() = x; else t.in.push_back(x); } poke(t);', 't.in.push_back(x); } poke(t);', 'rawspu'), ('spu_threads', 'if (full) t.in.back() = x; else t.in.push_back(x); } poke(t);', 'if (!full) t.in.push_back(x); } poke(t);', 'rawspu'),
    ('spu_threads', 'if (t.raw && t.out_full) { log(', 'if (false) { log(', 'rawspu'), ('spu_threads', '[&] { return !t.out_full; }); }', '[&] { return true; }); t.out_full = false; }', 'rawspu'),
    # what is not written has to say so
    ('spu_threads', 'if (k >= RAW_COUNT || o < LS) stop(', 'if (o < LS) stop(', 'rawstops'), ('spu_threads', 'if (k >= RAW_COUNT || o < LS) stop(', 'if (k >= RAW_COUNT) stop(', 'rawstops'),
    ('spu_threads', 'if (!raws[k].made) stop("%s at %X', 'if (false) stop("%s at %X', 'rawstops'), ('spu_threads', 'if (size != 4) stop("%s of %u bytes at register', 'if (false) stop("%s of %u bytes at register', 'rawstops'),
    ('spu_threads', 'if (t.raw) stop("%s writes %X to its interrupt mailbox', 'if (false) stop("%s writes %X to its interrupt mailbox', 'rawstops'), ('spu_threads', 'case 30: if (t.raw) break; return 1;', 'case 30: return 1;', 'rawstops'),
    ('spu_threads', 'case 0x100: if (t.raw) break; return next;', 'case 0x100: return next;', 'rawstops'), ('spu_threads', 'if (ea >= 0xF0000000) stop("%s: transfer to %X, an SPU of its group', 'if (false) stop("%s: transfer to %X, an SPU of its group', 'rawstops'),
    ('spu_threads', 'if (k >= RAW_COUNT || !raws[k].made) stop("%s: transfer', 'if (k >= RAW_COUNT) stop("%s: transfer', 'rawstops'), ('spu_threads', 'if (o + n > LS) stop("%s: transfer to %X, a register', 'if (false) stop("%s: transfer to %X, a register', 'rawstops'),
    # local store as main memory
    ('spu_threads', 'copy(g + ea, t.ls + lsa, n); _ReadWriteBarrier(); changed(ea, n); }', '_ReadWriteBarrier(); changed(ea, n); }', 'rawreach'), ('spu_threads', 'if (n >= 64 && maps_code(t, lsa, n)) code_arrives(t, lsa, ea, n); copy(t.ls + lsa, g + ea, n);', 'copy(t.ls + lsa, g + ea, n);', 'rawreach'),
    ('spu_threads', 'if (ea < 0xF0000000 || t.raw) { transfer_raw(t, put, lsa, ea, n); return; }', 'if (t.raw) { transfer_raw(t, put, lsa, ea, n); return; }', 'rawreach'),
]
