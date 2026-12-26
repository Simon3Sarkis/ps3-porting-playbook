#include "page.h"
#include "fetch.h"
#include "one_folder.h"
#include "prepare.h"
#include "options.h"
#include "skin.h"
#include <algorithm>
#include <windows.h>
namespace tmx::ui {
setup::DiscCheck as_check(const Found& f) { return { f.ok, f.message, f.warning }; }
std::string together(const Found& u, const Decrypted& d) { return !u.packages.empty() && d.rpcs3.empty() ? "The update is still in its packages, and only RPCS3 can unpack them. Choose your rpcs3.exe, not a folder with decrypted files." : ""; }
static setup::Answer slot_of(const Answer& a) { setup::Answer s; s.path = a.at; s.check = as_check(a.found); s.check.ok = s.check.ok && !a.at.empty(); s.check.more = a.more; s.seen = a.found.at; s.others = a.others; s.outside = a.outside; return s; }
static const char kNoSystem[] = "PS3UPDAT.PUP was not found.";
Key key_of(const setup::Choices& c) { return key_of(c.discs.size() > kRpcs3 ? c.discs[kRpcs3] : fs::path(), c.discs.size() > kSystem ? c.discs[kSystem] : fs::path()); }
Lacks lacks(const setup::Choices& c) {
    Lacks l; const Key k = key_of(c); const Found u = check_update(c.discs[kUpdate]); l.update = game_file().has_update && !update_parcels().empty() && !u.ok; l.rpcs3 = k.how == Key::NONE && cannot_unpack().empty(); l.system = !k.system.ok && (k.how == Key::NO_SYSTEM || k.how == Key::NONE); if (k.how == Key::NONE && !l.rpcs3) l.system = false; return l; }
void fill_page(setup::Options& o, const fs::path& home, const fs::path& downloads) {
    cannot_unpack_here = [] { return cannot_unpack(); };
    setup::DiscSlot disc, update, key, system; disc.label = "Game"; disc.folder_ok = true; disc.filter_name = "Disc images (*.iso)"; disc.empty_note = "Your own copy of the disc: an .iso, or a folder with PS3_GAME in it"; update.label = "Update " + update_number(); update.optional = without_update(); update.folder_ok = true; update.filter_name = "Update packages (*.pkg)"; update.filter = "*.pkg"; update.empty_note = "Installed in RPCS3, or its " + in_words(game_file().packages.size()) + " packages (.pkg)";
    key.label = "RPCS3"; key.folder_ok = true; key.filter_name = "RPCS3 (rpcs3.exe, or its .7z)"; key.filter = "rpcs3.exe;rpcs3*.7z"; key.empty_note = "A folder with rpcs3.exe, or the file as it is downloaded (.7z). It decrypts the game, once"; system.label = "PS3 system software"; system.filter_name = "PS3 system software (PS3UPDAT.PUP)"; system.filter = "*.PUP"; system.empty_note = "PS3UPDAT.PUP, or installed in RPCS3 already"; o.discs = { disc, update, key, system }; o.order = { kGame, kRpcs3, kSystem }; if (game_file().has_update) o.order.push_back(kUpdate);
    skin_from(home, {}, {}); o.skin = skin_now;
    o.look_note = "Put everything into one folder, together with this program, and press \"Look again\". The order does not matter, folders inside it are fine. Or drop a folder on this window."; o.look_filter_name = "Disc images (*.iso)"; o.look_filter = "*.iso";
    o.check_disc = [home](size_t i, const fs::path& p) { Found f = i == kGame ? check_disc(p) : i == kUpdate ? check_update(p) : i == kRpcs3 ? check_rpcs3(p) : check_system(p); if (i == kGame && f.ok) skin_from(home, {}, f.at); auto c = as_check(f); if (!f.ok) c.more = i == kUpdate ? update_help() : f.help; else if (f.warning) c.more = f.help; return c; };
    o.settle = [=](setup::Choices& c, std::vector<setup::DiscCheck>& says, std::vector<bool>& shown) {      // what one line brings, another does not need
        const bool looked = shown[kGame] || shown[kRpcs3] || shown[kSystem]; auto put = [&](size_t i, const Found& f) { says[i] = as_check(f); says[i].more = f.help; shown[i] = true; };
        if (!c.discs[kRpcs3].empty() || !c.discs[kSystem].empty()) { const Key k = key_of(c); if (k.rpcs3.ok) put(kRpcs3, k.rpcs3); if (k.system.ok) put(kSystem, k.system); else if (says[kSystem].ok || !shown[kSystem]) says[kSystem] = {}, says[kSystem].message = kNoSystem, shown[kSystem] = true; if (!says[kSystem].ok && says[kSystem].more.empty()) says[kSystem].more = rpcs3_help(true); }
        else if (looked) { if (says[kSystem].ok || !shown[kSystem]) says[kSystem] = {}, says[kSystem].message = kNoSystem, shown[kSystem] = true; if (says[kSystem].more.empty()) says[kSystem].more = rpcs3_help(true); }
        if (c.discs[kRpcs3].empty() && !says[kRpcs3].ok && looked && !shown[kRpcs3]) says[kRpcs3].message = "RPCS3 was not found.", says[kRpcs3].more = rpcs3_help(false), shown[kRpcs3] = true;
        c.without.assign(4, false); auto& u = says[kUpdate]; if (without_update()) c.without[kUpdate] = true, u = {}; };
    o.missing = [](const setup::Choices& c) { std::vector<setup::GetItem> v; if (!kFetches) return v; const Lacks l = lacks(c); if (l.rpcs3) v.push_back({ "RPCS3", "its makers, github.com/RPCS3", kRpcs3Parcel.bytes, false }); if (l.system) v.push_back({ "PS3 system software 4.93", "Sony, playstation.net", kSystemParcel.bytes, false }); if (l.update) v.push_back({ "Update " + update_number(), "Sony, playstation.net", update_bytes(), false }); return v; };
    o.get_note = "Only when you press the button, only these files, and only from these addresses. The game itself is never downloaded."; o.get_links = { { "RPCS3: its page and its licence", "https://github.com/RPCS3/rpcs3" }, { "Sony: the system software and its terms", "https://www.playstation.com/en-us/support/hardware/ps3/system-software/" } };
    o.get_steps = [=](const setup::Choices& c) { return get_steps(lacks(c), c.get_optional, downloads); }; o.got = [=](setup::Choices& c) { take_what_came(c, downloads); };
    o.together = [](const setup::Choices& c) -> std::string { if (c.discs.size() < 4 || c.discs[kRpcs3].empty()) return ""; Decrypted d; const Found k = check_rpcs3(c.discs[kRpcs3]); if (!k.ok) return ""; if (k.bare || !_wcsicmp(k.at.filename().c_str(), L"rpcs3.exe")) d.rpcs3 = k.at; else check_decryption(c.discs[kRpcs3], &d); return together(check_update(c.discs[kUpdate]), d); };
    o.look = [home](const fs::path& where, int slot, setup::StepContext& c) {
        Limits limits; limits.only = slot; const char* slow = getenv("TMX_LOOK_SLOW"); const DWORD rest = slow ? (DWORD)atoi(slow) : 0; std::error_code e;      // tests: ms for every folder, so that the search can be seen and stopped
        const Tell tell = [&](const std::string& now, uint64_t folders) { c.Detail(now); c.Progress((double)folders); if (rest) Sleep(rest); return !c.Cancelled(); };
        Look l = slot < 0 && fs::equivalent(where, home, e) ? look_near(home, { home }, tell) : look_through(where, { home }, tell, limits); setup::LookAnswer a; a.slots = { slot_of(l.game), slot_of(l.update), slot_of(l.key), slot_of(l.system) }; a.note = l.note; a.stopped = l.stopped; a.in = l.in; if (!l.game.at.empty()) skin_from(home, {}, l.game.at); return a; };
}
// ---- "Get what is missing"
std::vector<setup::Step> get_steps(const Lacks& l, bool update_too, const fs::path& folder) {
    std::vector<setup::Step> v; v.push_back({ "Looking at the folder", 0.1, [=](setup::StepContext&) -> std::string { uint64_t need = (l.rpcs3 ? kRpcs3Parcel.bytes : 0) + (l.system ? kSystemParcel.bytes : 0) + (l.update && update_too ? update_bytes() : 0) + (20 << 20), have = setup::FreeSpace(folder); if (std::string e = unusable(folder); !e.empty()) return e; return have < need ? "Not enough free space for the downloads: " + setup::FormatBytes(need) + " needed in " + utf8(folder) + ", " + setup::FormatBytes(have) + " free." : std::string(); } });
    if (l.rpcs3) v.push_back({ "Getting RPCS3", 3, [=](setup::StepContext& x) { return fetch(kRpcs3Parcel, folder, x); } }); if (l.system) v.push_back({ "Getting the PS3 system software", 14, [=](setup::StepContext& x) { return fetch(kSystemParcel, folder, x); } });
    if (l.update && update_too) v.push_back({ "Getting update " + update_number(), 12, [=](setup::StepContext& x) -> std::string { double at = 0; for (auto& p : update_parcels()) { const double share = (double)p.bytes / (double)update_bytes(); if (std::string e = fetch(p, folder / kUpdateFolder, x, at, share); !e.empty()) return e; at += share; } Steps s = steps_of(update_packages(folder / kUpdateFolder)); return s.cut.empty() && s.missing.empty() && s.use.size() == game_file().packages.size() ? "" : "The packages that came are not the whole update."; } }); return v;
}
void take_what_came(setup::Choices& c, const fs::path& folder) {
    c.discs.resize(4); const Lacks l = lacks(c); std::error_code e; if (fs::path p = folder / kRpcs3Parcel.file; l.rpcs3 && fs::exists(p, e)) c.discs[kRpcs3] = p; if (fs::path p = folder / kSystemParcel.file; l.system && fs::exists(p, e)) c.discs[kSystem] = p; if (fs::path p = folder / kUpdateFolder; l.update && check_update(p).ok) c.discs[kUpdate] = p; }
bool fill_choices(setup::Choices& c, const fs::path& folder, const std::vector<fs::path>& beside, std::string& said, std::vector<std::string>& why) {
    cannot_unpack_here = [] { return cannot_unpack(); }; Look l = look_through(folder, beside); c.discs.resize(4); int i = 0; bool all = true; for (Answer* a : { &l.game, &l.update, &l.key, &l.system }) { if (a == &l.update && without_update()) { i++; why.push_back(""); continue; } auto& d = c.discs[(size_t)i++]; said += a->found.message + (a->at.empty() ? "" : " " + utf8(a->at)) + "\n"; if (d.empty()) d = a->at; all &= !d.empty() || i == 4; const std::string& help = i == 2 ? std::string("Let RPCS3 install its packages (File, Install Packages).") : a->found.help; why.push_back(!d.empty() ? "" : a->found.message + (help.empty() ? "" : " " + help) + (a->found.at.empty() ? "" : " (" + utf8(a->found.at) + ")")); } if (!l.note.empty()) said += l.note + "\n"; return all;
}
}
