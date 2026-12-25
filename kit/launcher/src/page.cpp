#include "page.h"
#include "options.h"
#include <algorithm>
#include <windows.h>
namespace tmx::ui {
setup::DiscCheck as_check(const Found& f) { return { f.ok, f.message, f.warning }; }
std::string together(const Found& u, const Decrypted& d) { return !u.packages.empty() && d.rpcs3.empty() ? "The update is still in its packages, and only RPCS3 can unpack them. Choose your rpcs3.exe, not a folder with decrypted files." : ""; }
static setup::Answer slot_of(const Answer& a) { setup::Answer s; s.path = a.at; s.check = as_check(a.found); s.check.ok = s.check.ok && !a.at.empty(); s.check.more = a.more; s.seen = a.found.at; s.others = a.others; s.outside = a.outside; return s; }
static std::vector<uint8_t> picture(const fs::path& p) {              // the game's own, from the player's own copy
    Found f = check_disc(p); std::string b; if (f.image) { Image m; if (m.open(f.at, true)) if (auto* x = m.find("PS3_GAME/ICON0.PNG")) { b.resize((size_t)std::min<uint64_t>(x->bytes, 4 << 20)); if (!m.read(*x, 0, b.data(), b.size())) b.clear(); } } else if (f.ok) read_file((f.at / "PS3_GAME/ICON0.PNG").wstring(), b); return { b.begin(), b.end() };
}
void fill_page(setup::Options& o, const std::vector<fs::path>& beside) {
    setup::DiscSlot disc, update, key; disc.label = "Game"; disc.folder_ok = true; disc.filter_name = "Disc images (*.iso)"; disc.empty_note = "An .iso or a folder: " + game_file().edition + ", " + title_id(); update.label = "Update " + update_number(); update.folder_ok = true; update.filter_name = "Update packages (*.pkg)"; update.filter = "*.pkg"; update.empty_note = "Installed by RPCS3, or its " + in_words(game_file().packages.size()) + " packages (.pkg)";
    key.label = "RPCS3"; key.folder_ok = true; key.filter_name = "RPCS3 (rpcs3.exe)"; key.filter = "rpcs3.exe"; key.empty_note = "Your own rpcs3.exe decrypts the game, once"; if (kPlaysWithoutUpdate) update.without = "Play without the update (not recommended)"; o.discs = { disc, update, key };
    o.look_label = "Choose the folder with your game"; o.look_note = "Everything in it is found by itself. You can also drop it on this window."; o.recommended = std::string("Recommended: the game (ISO or folder, no difference) together with update ") + update_number() + "."; o.look_filter_name = "Disc images (*.iso)"; o.look_filter = "*.iso";
    o.check_disc = [](size_t i, const fs::path& p) { Found f = i == 0 ? check_disc(p) : i == 1 ? check_update(p) : check_decryption(p); auto c = as_check(f); if (!f.ok) c.more = i == 1 ? update_help() : f.help; return c; }; o.disc_art = [](size_t i, const fs::path& p) { return i ? std::vector<uint8_t>() : picture(p); };
    o.together = [](const setup::Choices& c) -> std::string { if (c.discs.size() < 3 || c.discs[1].empty() || c.discs[2].empty()) return ""; Decrypted d; std::error_code e; if (fs::path x = c.discs[2]; !_stricmp(utf8(x.filename()).c_str(), "rpcs3.exe") || fs::exists(x / "rpcs3.exe", e)) d.rpcs3 = x; return together(check_update(c.discs[1]), d); };
    o.look = [beside](const fs::path& where, int slot, setup::StepContext& c) {
        Limits limits; limits.only = slot; const char* slow = getenv("TMX_LOOK_SLOW"); const DWORD rest = slow ? (DWORD)atoi(slow) : 0;      // tests: ms for every folder, so that the search can be seen and stopped
        Look l = look_through(where, beside, [&](const std::string& now, uint64_t folders) { c.Detail(now); c.Progress((double)folders); if (rest) Sleep(rest); return !c.Cancelled(); }, limits); setup::LookAnswer a; a.slots = { slot_of(l.game), slot_of(l.update), slot_of(l.key) }; a.note = l.note; a.stopped = l.stopped; if (!l.game.at.empty()) a.art = picture(l.game.at); return a; };
}
bool fill_choices(setup::Choices& c, const fs::path& folder, const std::vector<fs::path>& beside, std::string& said, std::vector<std::string>& why) {
    Look l = look_through(folder, beside); c.discs.resize(3); int i = 0; bool all = true; for (Answer* a : { &l.game, &l.update, &l.key }) { auto& d = c.discs[(size_t)i++]; said += a->found.message + (a->at.empty() ? "" : " " + utf8(a->at)) + "\n"; if (d.empty()) d = a->at; all &= !d.empty(); const std::string& help = i == 2 ? std::string("Let RPCS3 install it (right click on the game, Check for Game Updates).") : a->found.help; why.push_back(!d.empty() ? "" : a->found.message + (help.empty() ? "" : " " + help) + (a->found.at.empty() ? "" : " (" + utf8(a->found.at) + ")")); } if (!l.note.empty()) said += l.note + "\n"; return all;
}
}
