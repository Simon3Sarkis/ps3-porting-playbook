#include "trophies_page.h"
#include "trophies.h"
#include "menu_texts.h"
#include <atomic>
#include <ctime>
#include <memory>
#include <mutex>
#include <thread>
#ifndef _WIN32
#include <windows.h>
#endif
namespace tmx::rt::menus {
using std::string; namespace {
constexpr size_t kLabel = 26;                                         // letters that fit beside the values
string day_of(uint64_t t) { std::tm m{}; const __time64_t x = (__time64_t)t; char b[16]; return _localtime64_s(&m, &x) || !strftime(b, sizeof b, "%Y-%m-%d", &m) ? "" : b; }
string grade(char g) { return tr(g == 'P' ? "Platinum" : g == 'G' ? "Gold" : g == 'S' ? "Silver" : "Bronze"); }
string cut(const string& s) { if (letters(s) <= kLabel) return s; size_t n = 0, k = 0; while (n < s.size() && (k < kLabel - 2 || ((unsigned char)s[n] & 0xC0) == 0x80)) k += ((unsigned char)s[n++] & 0xC0) != 0x80; while (n && (s[n - 1] == ' ' || s[n - 1] == ',')) n--; return s.substr(0, n) + "..."; }
string sentence(const string& s) { return s.empty() || s.back() == '.' || s.back() == '!' || s.back() == '?' ? s : s + "."; }
More page() {
    trophies::All a; More p; p.title = "TROPHIES"; if (!trophies::all(a)) return p; p.title = upper(tr(trophies::game::page)) + "   " + std::to_string(a.earned) + " / " + std::to_string(a.list.size());
    for (auto& t : a.list) {
        MoreLine l{ "tro:" + std::to_string(t.number), t.secret ? tr("Secret trophy") : cut(t.name), trophies::game::grades ? grade(t.grade) : t.when ? "" : "-", false, "", !t.when }; int have = 0, of = 0; const bool lost = !t.when && (trophies::game::needs_servers(t.number) || (t.grade == 'P' && trophies::game::servers));
        if (t.when > 1) l.value += "  " + day_of(t.when); l.hint = t.secret ? tr("Its name and what to do for it are shown when you have it.") : (cut(t.name) == t.name ? "" : sentence(t.name) + "  ") + sentence(t.detail);
        if (lost) l.hint += "  " + tr(t.grade == 'P' ? "It needs all the others, also those from games over the network." : "Only in games over the network: this port has none, and Sony's servers are gone."); else if (!t.when && trophies::game::progress(t.number, have, of)) { l.value = std::to_string(have) + " / " + std::to_string(of); l.hint += "  " + filled(tr("So far: %1 of %2."), std::to_string(have), std::to_string(of)); }
        p.lines.push_back(std::move(l)); } return p;
}
// The picture of the chosen line, for player.cpp. It is there as long as the page asks for it
std::mutex m; std::shared_ptr<const trophies::Card> now; int asked = -1; bool in_match, asked_in; double seen; bool busy;
void choose(const string& id, double time) {
    std::lock_guard l(m); if (!id.starts_with("tro:") || !trophies::game::grades) { seen = 0; return; }      /* a list without grades has no pictures either */ seen = time; const int n = atoi(id.c_str() + 4); if ((n == asked && in_match == asked_in) || busy) return; asked = n; asked_in = in_match; busy = true;
    std::thread([n, narrow = in_match] {
        auto c = std::make_shared<trophies::Card>(); c->narrow = narrow; trophies::All a; if (trophies::all(a)) for (auto& t : a.list) if ((int)t.number == n) { c->colour = trophies::colour_of(t.grade); c->head = t.when ? day_of(t.when) : ""; c->name = tr(trophies::cup(t.grade)); if (!t.secret) c->picture = trophies::picture(t.number); if (!t.when) for (auto& x : c->picture.px) { const uint32_t g = ((x & 255) * 7 + (x >> 8 & 255) * 38 + (x >> 16 & 255) * 19) >> 7; x = (x & 0xFF000000) | g * 0x10101; } }      // grey until it is earned
        std::lock_guard l(m); now = c; busy = false; }).detach();
}
}
std::shared_ptr<const trophies::Card> trophy_beside(double time) { std::lock_guard l(m); return seen && time - seen < 0.25 ? now : nullptr; }
void trophies_into(Outside& o) {
    o.more_on_top = [] { trophies::All a; std::vector<MoreLine> v; if (trophies::all(a)) v.push_back({ "trophies", trophies::game::page, "", false, std::to_string(a.earned) + " / " + std::to_string(a.list.size()) + "." + (trophies::game::grades ? "  " + tr("The trophies of the game: which you have, and what the others ask for.") : string()) }); return v; };
    auto more = o.more; o.more = [more](const string& id, bool match) { if (id == "trophies") { std::lock_guard l(m); in_match = match; } return id == "trophies" ? page() : more ? more(id, match) : More{}; }; auto ok = o.more_ok; o.more_ok = [ok](const string& id) { return id == "trophies" ? id : id.starts_with("tro:") ? string() : ok ? ok(id) : string(); };
    auto news = o.more_news; o.more_news = [news] { return (news ? news() : 0u) * 31u + trophies::news(); }; o.more_at = choose;
}
}
