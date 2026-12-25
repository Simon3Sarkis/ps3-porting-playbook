#include "finder.h"
#include "one_folder.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <windows.h>
namespace tmx::ui {
static bool same(const std::wstring& a, const wchar_t* b) { return !_wcsicmp(a.c_str(), b); }
static bool ends(const std::wstring& a, const wchar_t* b) { size_t n = wcslen(b); return a.size() > n && !_wcsicmp(a.c_str() + a.size() - n, b); }
static std::string lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; }
static bool sounds_right(const fs::path& p) { std::string s = lower(utf8(p.filename())); std::erase_if(s, [](char c) { return strchr(" _-.", c); }); return s.find("twistedmetal") != s.npos || s.find("bcus98106") != s.npos; }      // a file that cannot be looked into says something by its name only
const char* update_help() { return kPlaysWithoutUpdate ? "The game with update 1.06 is recommended: all fixes and options of this port are tested with it. The easiest way to get it: the button \"Get what is missing\". Or let RPCS3 install its five packages (File, Install Packages) and press \"Look again\" here." : "The easiest way: let RPCS3 install its five packages (File, Install Packages) and press \"Look again\" here. The port is made from version 1.06 and does not run without it."; }
// Where a link leads. Empty: nowhere
static std::wstring target(const fs::path& p) { HANDLE h = CreateFileW(far_name(p).c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr); if (h == INVALID_HANDLE_VALUE) return {}; std::wstring s(32768, 0); s.resize(GetFinalPathNameByHandleW(h, s.data(), (DWORD)s.size(), 0)); CloseHandle(h); if (!s.empty() && s.back() != L'\\') s += L'\\'; return s; }
static bool inside(const std::wstring& a, const std::wstring& b) { return a.size() >= b.size() && !_wcsnicmp(a.c_str(), b.c_str(), b.size()); }      // a is b or lies below it
static bool is_rpcs3(const fs::path& p) { return same(p.filename().wstring(), L"rpcs3.exe"); } static std::wstring slashed(const fs::path& p) { std::wstring s = p.wstring(); return s.ends_with(L'\\') || s.ends_with(L'/') ? s : s + L'\\'; }
struct Find { fs::path at; Found found; int rank, depth, order; std::string more; };      // rank: 100 = can be used; 96 = an older update, only if there is no better one; below that the one with the most to say to the player wins
struct Finder {
    const Tell& tell; const Limits& limits; Look look; std::vector<Find> games, updates, keys, raw, systems; std::vector<Package> packages; fs::path root, skip; bool near_only = false;      /* raw: RPCS3 without system software, or still in its archive; systems: PS3UPDAT.PUP; skip: looked at already */
    std::vector<fs::path> beside; std::vector<std::wstring> seen; int others = 0, archives = 0; bool asked = false; Answer out_key, out_update; std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now(); double all_at = 0;
    double since() const { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(); }
    static const Find* unpacks(const std::vector<Find>& v) { for (auto& x : v) if (x.rank == 100 && is_rpcs3(x.at)) return &x; return nullptr; }      // files that are decrypted already are as good as RPCS3, but not for an update in packages
    bool can_make() const { return std::any_of(raw.begin(), raw.end(), [](auto& x) { return x.found.ok; }) && !systems.empty() && std::any_of(systems.begin(), systems.end(), [](auto& x) { return x.found.ok; }); }      // the setup makes a complete RPCS3 of its own from the two
    static bool any(const std::vector<Find>& v) { return std::any_of(v.begin(), v.end(), [](auto& x) { return x.rank == 100; }); }
    static void add(std::vector<Find>& v, const fs::path& at, const Found& f, int rank, int depth, std::string more = {}) { for (auto& x : v) if (x.at == at) return; v.push_back({ at, f, f.ok ? (!f.version.empty() && f.version < "1.06" && rank != 91 ? 96 : 100) : rank, depth, (int)v.size(), std::move(more) }); }
    void game(const fs::path& at, int depth) { Found f = check_disc(at); bool ours = f.id == kTitleId, sister = f.message.find("another edition") != f.message.npos; if (!f.ok && !ours && !sister && !f.id.empty()) others++; add(games, at, f, ours ? 90 : sister ? 70 : f.message.find("encrypted") != f.message.npos ? (sounds_right(at) ? 85 : 40) : f.id.empty() ? (sounds_right(at) ? 60 : 5) : 20, depth); }
    void update(const fs::path& at, int depth) { Found f = check_update(at); if (f.ok || f.id == kTitleId) add(updates, at, f, 90, depth); }
    void key(const fs::path& at, int depth) { Found f = check_rpcs3(at); if (f.bare) add(raw, at, f, 91, depth); else add(keys, at, f, 91, depth); if (is_rpcs3(at)) update(rpcs3_drive(at, "/dev_hdd0/") / "game" / kTitleId, depth + 1); }
    void image(const fs::path& at, int depth) {                       // whose it is stands at the beginning; only ours is looked at from one end to the other
        Image i; if (i.open(at, true)) { auto* s = i.find("PS3_GAME/PARAM.SFO"); if (!s) return; std::string b((size_t)std::min<uint64_t>(s->bytes, 1 << 16), 0); auto v = i.read(*s, 0, b.data(), b.size()) ? read_sfo(b) : std::map<std::string, std::string>(); if (!v.empty() && v["TITLE_ID"] != kTitleId && v["TITLE"].find("Twisted Metal") == std::string::npos && v["TITLE"].find("TWISTED METAL") == std::string::npos) { others++; Found f; f.id = v["TITLE_ID"]; f.message = "This is another game: " + f.id + " (" + v["TITLE"] + ")."; add(games, at, f, 20, depth); return; } } else if (!sounds_right(at)) return;
        game(at, depth);
    }
    void file(const fs::path& d, const Entry& x, int depth) {
        const std::wstring& n = x.name; fs::path at = d / n; auto stem = [&](size_t cut) { return n.substr(0, n.size() - cut); };
        if (ends(n, L".iso")) { if (x.away()) { Found f; f.message = "\"" + utf8(fs::path(n)) + "\" is not on this PC, only in the cloud. Let Windows download it first (right click, Always keep on this device)."; add(games, at, f, sounds_right(at) ? 85 : 10, depth); } else image(at, depth); }
        else if (ends(n, L".iso.0") || ends(n, L".iso.001") || ends(n, L".66600")) { bool good = sounds_right(at); std::wstring s = ends(n, L".66600") ? stem(6) : stem(ends(n, L".001") ? 4 : 2); Found f; f.message = "\"" + utf8(fs::path(s)) + "\" is cut into pieces (" + utf8(fs::path(n).extension()) + " and so on). They have to be joined into one .iso first."; add(games, at, f, good ? 80 : 35, depth, "The program that made the pieces can join them, or a tool for PlayStation 3 images. Then press \"Look again\"."); }
        else if (x.away() && (ends(n, L".pkg") || ends(n, L".pup") || looks_like_rpcs3(n))) { Found f; f.message = "\"" + utf8(fs::path(n)) + "\" is not on this PC, only in the cloud. Let Windows download it first (right click, Always keep on this device)."; add(ends(n, L".pkg") ? updates : ends(n, L".pup") ? systems : raw, at, f, 60, depth); }
        else if (ends(n, L".pkg")) { Package k; if (!read_package(at, k)) return; if (k.title != kTitleId && (k.label.find("TWISTED") != k.label.npos)) { Found f; f.id = k.title; f.message = "\"" + utf8(fs::path(n)) + "\" belongs to another edition of Twisted Metal: " + k.title + ". The port is made from the disc for the USA, BCUS98106, and works only with that one."; add(games, at, f, 70, depth); } packages.push_back(k); }
        else if (ends(n, L".pup")) { Found f = check_system(at); for (auto& s : systems) if (s.at == at) return; systems.push_back({ at, f, f.ok ? (f.warning ? 97 : 100) : 60, depth, (int)systems.size(), "" }); }
        else if (looks_like_rpcs3(n)) { Found f = check_rpcs3(at); for (auto& s : raw) if (s.at == at) return; raw.push_back({ at, f, f.ok ? 99 : 60, depth, (int)raw.size(), f.help }); }
        else if (ends(n, L".zip") || ends(n, L".rar") || ends(n, L".7z") || ends(n, L".7z.001") || ends(n, L".zip.001")) { Found f; f.message = "\"" + utf8(fs::path(n)) + "\" is an archive. Unpack it first."; archives++; if (sounds_right(at)) add(games, at, f, 75, depth, "Right click on it and choose Extract All, or use the program that made it. Then press \"Look again\"."); }
    }
    void folder(const fs::path& d, int depth, std::vector<std::pair<fs::path, int>>& next) {
        std::vector<Entry> v; unsigned long bad = list_folder(d, v); look.folders++; if (bad) { std::error_code e; if (bad == ERROR_ACCESS_DENIED) look.closed++; else if (!fs::exists(far_name(root), e)) look.gone = true; if (v.empty()) return; }      // gone: a drive that was pulled out
        auto has = [&](const wchar_t* n, bool dir) { return std::any_of(v.begin(), v.end(), [&](auto& x) { return same(x.name, n) && x.folder() == dir; }); };
        const bool disc = has(L"PS3_GAME", true), installed = has(L"PARAM.SFO", false) && has(L"USRDIR", true), port = has(L"Twisted Metal.exe", false) && (has(L"tools", true) || has(L"bin", true)), emulator = has(L"rpcs3.exe", false), drive = same(d.filename().wstring(), L"game") && same(d.parent_path().filename().wstring(), L"dev_hdd0");
        if (disc) game(d, depth); if (installed && !disc) update(d, depth); else if (installed) { Found f = check_update(d); if (f.ok && f.packages.empty()) add(updates, d, f, 90, depth); } if (emulator) key(d / "rpcs3.exe", depth); if (has(L"EBOOT.elf", false) && has(L"libsre.prx", false)) key(d, depth);
        for (auto& x : v) {
            if (!x.folder()) { file(d, x, depth + 1); continue; } const std::wstring& n = x.name;
            if (((disc || installed) && (same(n, L"PS3_GAME") || same(n, L"PS3_UPDATE") || same(n, L"USRDIR") || same(n, L"TROPDIR"))) || (port && (same(n, L"data") || same(n, L"tools") || same(n, L"bin") || same(n, L"licenses"))) || (emulator && (_wcsnicmp(n.c_str(), L"dev_flash", 9) == 0 || same(n, L"cache") || same(n, L"qt6") || same(n, L"GuiConfigs"))) || (drive && !same(n, L"BCUS98106"))) continue;
            if (same(n, L"$RECYCLE.BIN") || same(n, L"System Volume Information") || same(n, L"WinSxS") || (same(n, L"Windows") && d == d.root_path())) continue;
            if (depth + 1 > limits.depth) { look.enough = true; continue; } fs::path at = d / n;
            if (x.link()) { std::wstring t = target(at); if (t.empty() || std::any_of(seen.begin(), seen.end(), [&](auto& s) { return inside(t, s) || inside(s, t); })) continue; seen.push_back(t); }      // a link is followed if it leads to where nobody has been and where nobody will come: so there are no circles
            if (!skip.empty() && !_wcsicmp(at.c_str(), skip.c_str())) continue; next.push_back({ at, depth + 1 });
        }
    }
    void walk(const fs::path& r, int deepest) {
        root = r; seen.push_back(target(r)); std::vector<std::pair<fs::path, int>> now{ { r, 0 } }, next; for (int depth = 0; !now.empty() && depth <= deepest; depth++) {      // level by level: what lies near is found first
            for (auto& [d, deep] : now) { if (tell && !tell(utf8(d), look.folders)) { look.stopped = true; return; } if (look.folders >= limits.folders || since() > limits.seconds) { look.enough = true; return; } folder(d, deep, next); if (look.gone) return; if (!all_at && complete()) all_at = since(); if (all_at && since() - all_at > limits.after) return; }
            if (all_at) return; now.swap(next); next.clear(); }
    }
    // RPCS3 mostly lies somewhere else, and the update is in it: asked for once, as soon as there is a game that needs them
    void outside() {
        if (asked || limits.only >= 0) return; asked = true; out_key.outside = out_update.outside = true; fs::path r; Found f; if (auto* k = unpacks(keys)) r = k->at, f = k->found; else if ((any(keys) && any(updates)) || can_make()) return; else { if (tell) tell("RPCS3", look.folders); r = find_rpcs3(beside); if (r.empty()) return; f = check_decryption(r); out_key.found = f; if (f.ok) out_key.at = r; else out_key.found.at = r; }
        if (!is_rpcs3(r)) return; fs::path at = rpcs3_drive(r, "/dev_hdd0/") / "game" / kTitleId; Found u = check_update(at); if (!u.packages.empty() || u.id != kTitleId) return; out_update.found = u; if (u.ok) out_update.at = at, out_update.found.message = u.warning ? u.message : "Version 1.06, as your RPCS3 has installed it."; else out_update.found.at = at;
    }
    bool complete() { if (limits.only >= 0) return limits.only == 3 ? any(systems) : limits.only == 2 ? any(keys) || any(raw) : any(limits.only == 0 ? games : updates); if (!any(games)) return false; outside(); Steps s; return (any(keys) || !out_key.at.empty() || can_make()) && (any(updates) || (!out_update.at.empty() && !out_update.found.warning) || ((unpacks(keys) || !out_key.at.empty() || can_make()) && packages.size() >= kPackages && (s = steps_of(packages)).missing.empty() && s.cut.empty())); }
    static Answer best(std::vector<Find>& v, bool choice) { Answer a; if (v.empty()) return a; std::stable_sort(v.begin(), v.end(), [](auto& x, auto& y) { return x.rank != y.rank ? x.rank > y.rank : x.depth != y.depth ? x.depth < y.depth : x.found.image < y.found.image; }); a.found = v[0].found; a.more = v[0].more; if (v[0].rank < 96) { a.found.at = v[0].at; return a; } a.at = v[0].at; if (choice) for (size_t i = 1; i < v.size() && v[i].rank == v[0].rank; i++) a.others.push_back(v[i].at); return a; }
    void add_packages() {                                             // together, wherever they lie: the update is the folder that holds them all
        if (packages.empty()) return; std::wstring all; for (auto& k : packages) if (k.title == kTitleId) { fs::path d = k.at.parent_path(); if (all.empty()) all = slashed(d); while (!inside(slashed(d), all)) all = slashed(fs::path(all.substr(0, all.size() - 1)).parent_path()); }
        if (all.empty()) { Found f; f.id = packages[0].title; f.message = packages.size() > 1 ? "Update 1.06 was not found. The packages here belong to other games, for example " + f.id + "." : "Update 1.06 was not found. The package here belongs to another game: " + f.id + "."; add(updates, packages[0].at, f, 10, 1); return; }
        fs::path at = all; if (at != at.root_path()) at = all.substr(0, all.size() - 1); Found f = check_update(at); if (f.ok && f.packages.empty()) return; if (Steps s = steps_of(packages); !f.ok && s.missing.empty() && s.cut.empty()) f.message = "The five packages of the update lie far apart. Put them into one folder."; const bool installed = any(updates); if (!installed) std::erase_if(updates, [&](auto& x) { return x.at == at; });      // installed is better: nothing to unpack, nothing that can go wrong
        if (!installed) add(updates, at, f, 95, 1);
    }
    Look finish() {
        std::error_code e; if (!root.empty() && !fs::exists(far_name(root), e)) { look.gone = true; games.clear(); updates.clear(); keys.clear(); packages.clear(); others = archives = 0; }
        add_packages(); if (!look.stopped) outside(); look.update = best(updates, true); if (look.update.at.empty() && (!out_update.at.empty() || (out_update.found.id == kTitleId && updates.empty()))) look.update = out_update; if (!look.update.at.empty() && look.update.found.warning && !out_update.at.empty() && out_update.found.version > look.update.found.version) look.update = out_update; if (!look.update.at.empty() && look.update.found.warning) look.update.more = look.update.found.help;
        if (limits.only < 0 && !look.update.found.packages.empty() && (unpacks(keys) || !out_key.at.empty() || can_make())) std::erase_if(keys, [](auto& x) { return !is_rpcs3(x.at); }); look.key = best(keys, true); look.system = best(systems, false);
        if (look.key.at.empty()) {                                     // in this order: made of what lies here, a complete one somewhere else on this PC, one without system software, and then what is wrong
            std::stable_sort(raw.begin(), raw.end(), [](auto& x, auto& y) { return x.rank > y.rank; }); Answer own; if (!raw.empty() && raw[0].found.ok) own.at = raw[0].at, own.found = raw[0].found; const bool bare = !out_key.found.at.empty() && check_rpcs3(out_key.found.at).ok;
            if (!own.at.empty() && (can_make() || out_key.at.empty())) look.key = own; else if (!out_key.at.empty()) look.key = out_key; else if (bare) look.key = out_key, look.key.at = out_key.found.at, look.key.found = check_rpcs3(look.key.at), look.key.outside = false; else if (!raw.empty()) look.key.found = raw[0].found, look.key.found.at = raw[0].at, look.key.more = raw[0].more; else if (keys.empty() && !out_key.found.message.empty()) look.key = out_key; }
        look.game = best(games, true); const fs::path exe = !look.key.at.empty() ? look.key.at : look.key.found.at; const bool rpcs3 = is_rpcs3(exe); if (look.game.at.empty() && rpcs3 && limits.only < 0) if (fs::path at = rpcs3_game(exe); !at.empty()) { Found f = check_disc(at); if (f.ok) { f.message += " Your RPCS3 knows where it is."; look.game = { at, f, "", {}, true }; } }
        if (look.game.at.empty()) {
            auto& f = look.game.found; const int rank = games.empty() ? 0 : games[0].rank; if (rank < 20) f = {}, f.message = "Twisted Metal was not found here."; else if (rank == 20 && others > 1) f = {}, f.message = std::to_string(others) + " other games are here, but not Twisted Metal.";
            if (look.game.more.empty() && rank < 70 && rank != 40) look.game.more = std::string("It is the edition for the USA, BCUS98106: a decrypted disc image (.iso), or a folder with PS3_GAME in it.") + (rank < 20 && archives ? " Archives (.zip, .rar, .7z) are not looked into: if the game is in one, unpack it first." : ""); }
        if (look.update.at.empty()) { if (look.update.found.message.empty()) look.update.found.message = "Update 1.06 was not found."; look.update.more = update_help(); }
        if (look.key.at.empty()) { if (look.key.found.message.empty()) look.key.found.message = "RPCS3 was not found."; if (look.key.more.empty()) look.key.more = !look.key.found.help.empty() ? look.key.found.help + " Then press \"Look again\"." : rpcs3 || !raw.empty() ? "" : rpcs3_help(false); }
        if (look.system.at.empty() && look.system.found.message.empty()) look.system.found.message = "PS3UPDAT.PUP was not found.";
        if (look.gone) look.note = root.has_root_name() && !fs::exists(root.root_path(), e) ? "Drive " + utf8(root.root_name()) + " is not there any more. Connect it and press \"Look again\"." : "This folder is not there any more.";
        else if (look.stopped) look.note = "Stopped: not every folder was looked at."; else if (near_only) {} else if (look.enough && !(all_at || !look.game.at.empty())) look.note = "This is a very big place, and not every folder was looked at. Choose a folder nearer to the game.";
        else if (look.closed && look.folders == 1) look.note = "Windows does not allow this folder to be opened. Choose another one, or allow reading it."; else if (look.closed && (look.game.at.empty() || look.update.at.empty())) look.note = std::to_string(look.closed) + (look.closed > 1 ? " folders" : " folder") + " could not be opened: Windows does not allow it.";
        return std::move(look);
    }
};
static Look look_inside(const fs::path& given, const std::vector<fs::path>& beside, const Tell& tell, const Limits& limits) {
    Finder f{ tell, limits }; std::error_code e; fs::path p = given.lexically_normal(); if (!p.has_filename() && p != p.root_path()) p = p.parent_path(); const bool file = fs::is_regular_file(p, e); fs::path d = file ? p.parent_path() : p;
    if (file) { Entry x; x.name = p.filename().wstring(); if (same(x.name, L"rpcs3.exe")) f.key(p, 0); else if (ends(x.name, L".iso")) f.game(p, 0); else f.file(d, x, 0); if (!_stricmp(utf8(p.extension()).c_str(), ".pkg") && f.packages.empty()) { Found w = check_update(p); f.add(f.updates, p, w, 85, 0); } }
    for (int i = 0; i < 2; i++) { std::wstring n = d.filename().wstring(), up = d.parent_path().filename().wstring(); if (same(n, L"PS3_GAME") || (same(n, L"USRDIR") && (same(up, L"PS3_GAME") || fs::exists(d.parent_path() / "PARAM.SFO", e)))) d = d.parent_path(); }      // chosen one or two steps too deep
    if (d.empty()) d = p; f.beside = beside; f.beside.insert(f.beside.begin(), d); auto hand = f.games; const int not_ours = f.others; f.packages.clear(); f.walk(d, file ? 3 : limits.depth); if (!hand.empty()) { if (hand[0].rank < 90 && not_ours == 0) hand[0].rank = 90; f.games = hand; f.others = not_ours; }      // a file that was chosen by hand is the one that is meant, also when it is wrong
    return f.finish();
}
static Look nothing_read() { Look l; l.gone = true; l.game.found.message = "Twisted Metal was not found here."; l.update.found.message = "Update 1.06 was not found."; l.update.more = update_help(); l.key.found.message = "RPCS3 was not found."; l.key.more = rpcs3_help(false); l.system.found.message = "PS3UPDAT.PUP was not found."; l.note = "This folder could not be read to the end. If it is on a drive that was taken away, connect it and press \"Look again\"."; return l; }
Look look_near(const fs::path& home, const std::vector<fs::path>& beside, const Tell& tell) {
    const fs::path up = folder_above(home); const bool wide = !up.empty() && (up == up.root_path() || up.parent_path() == up.root_path()); Limits limits; limits.seconds = 20; limits.after = 1; limits.folders = 20000; limits.depth = 6;
    try { Finder f{ tell, limits }; f.beside = beside; f.near_only = true; f.skip = home; f.walk(home, 6); if (!up.empty() && !f.look.stopped && !f.complete()) f.all_at = 0, f.walk(up, wide ? 3 : 6); Look l = f.finish(); auto below = [&](const fs::path& p) { return !p.empty() && inside(slashed(p), slashed(home)); }; l.in = up.empty() || below(l.game.at) ? home : up; return l; } catch (const std::exception&) { return nothing_read(); }
}
Look look_through(const fs::path& given, const std::vector<fs::path>& beside, const Tell& tell, const Limits& limits) {
    try { return look_inside(given, beside, tell, limits); } catch (const std::exception&) {      // a drive that goes away can fail anywhere: that is a word to the player, not the end of the program
        return nothing_read(); }
}
}
