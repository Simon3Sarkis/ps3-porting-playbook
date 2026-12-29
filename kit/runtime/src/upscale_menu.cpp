// See upscale_menu.h. Nothing here goes to the internet before the player chooses a maker's line and DOWNLOAD on its page; the first thing that comes is the licence, the rest only when it was accepted
#include "upscale_menu.h"
#include "upscale_fetch.h"
#include "menu_texts.h"
#include "gpu.h"
#include "../../launcher/src/pc_settings.h"
#include <algorithm>
#include <cstring>
#include <windows.h>
#ifdef _WIN32
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#endif
namespace tmx::rt { void log(const char* format, ...); }
namespace tmx::rt::menus {
using std::string; namespace up = tmx::rt::gpu::upscale;
static const char* const kWords[up::MAKERS] = { "off", "fsr3", "fsr4", "dlss", "xess" };
static up::Maker maker_of(const string& w) { for (gpu::u32 i = 0; i < up::MAKERS; i++) if (w == kWords[i]) return (up::Maker)i; return up::OFF; }
static string fill(string s, const string& a, const string& b = {}) { for (auto [k, v] : { std::pair<const char*, const string*>{ "%1", &a }, { "%2", &b } }) if (size_t i = s.find(k); i != s.npos) s.replace(i, 2, *v); return s; }
static string megabytes(uint64_t n) { return std::to_string((n + 500000) / 1000000) + " MB"; }
// Why a maker cannot be chosen, one sentence
static string reason(up::Maker m) {
    const char* w = up::why_not(m); if (!w) return {}; const string x = w; static const char* const kNeeds[up::MAKERS] = { "", "", "Needs a Radeon RX 6000 or newer.", "Needs a GeForce RTX card.", "This graphics card or its driver cannot run XeSS." };
    if (x == "linux") return m == up::FSR4 ? "AMD has FSR 4 for Windows only so far." : "Intel has XeSS for Windows only so far.";
    if (!up::card_can(m)) return kNeeds[m]; if (x == "effects") return "Needs \"Effects on the graphics card\"."; if (x == "files") return "Its files are not here yet: see \"Upscaling downloads\" below."; if (x == "restart") return "Its files are here. Restart the game to use it."; if (x == "going") return "It is taken away when the game starts the next time.";
    if (x == "offer") return "AMD's files do not offer FSR 4 for this card and driver."; if (x == "driver") return "Needs a newer driver for the graphics card."; if (x == "refused") return "The driver of this graphics card refuses what it needs."; return "It does not work on this PC. More is in the log.";
}
// What a step is good for: from the comparison with pictures at full size (tests/upscale). Driving fast, FSR 3 Performance is no better than a lower resolution
static const char* good_for(up::Maker m, const char* step) {
    const string s = step; if (s == "native") return "Not drawn smaller: only the edges get smoother."; if (s == "quality") return "The best choice for most."; if (s == "ultra_quality" || s == "ultra_quality_plus") return "Sharper than Quality, a little slower."; if (s == "balanced") return "Between Quality and Performance.";
    if (s == "performance") return m == up::FSR3 ? "For a weak card and 4K. Blurred when you move fast: Quality is better then." : "For 4K, or a weak card. Less sharp when you move fast."; return "Only for a very weak card at 4K: clearly less sharp.";
}
static bool on() { return up::now().maker != up::OFF; }
void upscale_rows() {
    pc::grey("upscaling_quality", [] { return on() ? string() : string("Only while \"Upscaling\" is on."); });
    pc::hide("dlss_preset", [] { return pc::value("upscaling") != "dlss"; }); pc::grey("dlss_preset", [] { return up::now().maker == up::DLSS ? string() : reason(up::DLSS); });
    for (const char* k : { "supersampling", "antialiasing" }) pc::grey(k, [] { return on() ? string("Upscaling does this now.") : string(); });
    // A maker that is not in this build (the public source has no NVIDIA and no Intel headers) is no choice at all; one that this PC cannot use stays, with the reason
    pc::dress("upscaling", [](pc::Row& r) {
        const auto is = [&](int i) { return i >= 0 && i < (int)r.choices.size() ? r.choices[(size_t)i].value : string("off"); }; const string chosen = is(r.index), first = is(r.original); std::erase_if(r.choices, [](const pc::Choice& c) { const char* w = up::why_not(maker_of(c.value)); return w && !strcmp(w, "absent"); });
        r.index = r.original = 0; for (int i = 0; i < (int)r.choices.size(); i++) { auto& c = r.choices[(size_t)i]; c.unavailable = reason(maker_of(c.value)); if (c.value == chosen) r.index = i; if (c.value == first) r.original = i; } });
    // "Quality (1706 x 960)", only while an upscaler is chosen: in brackets, because a name too long for its place loses what is in them (brief() in menu_book.h). The maker's own name, and what the scene is drawn at then. Steps that this maker does not have are not in the row
    pc::dress("upscaling_quality", [](pc::Row& r) {
        up::Maker m = maker_of(pc::value("upscaling")); if (m == up::OFF || !up::can(m)) m = up::now().maker == up::OFF ? up::FSR3 : up::now().maker; const up::Step* l; const int n = up::steps(m, l); gpu::u32 w = 0, h = 0; if (pc::value("upscaling") != "off") gpu::size_whole(w, h);      /* while it is off nothing is drawn smaller, and a size here would only confuse */ const string chosen = r.index >= 0 && r.index < (int)r.choices.size() ? r.choices[(size_t)r.index].value : "quality"; std::vector<pc::Choice> v; r.index = r.original = -1;
        for (int i = 0; i < n; i++) { gpu::u32 a, b; up::render_size({ m, (gpu::u32)i }, w, h, a, b); v.push_back({ tr(l[i].name) + (w ? " (" + std::to_string(a) + " x " + std::to_string(b) + ")" : string()), l[i].word, good_for(m, l[i].word), "" }); if (chosen == l[i].word) r.index = i; if (!strcmp(l[i].word, "quality")) r.original = i; }
        if (r.index < 0) r.index = r.original; r.choices = v; });
}
// ---- what really runs, for the hint of the rows
static const char* title_of(up::Maker m) { static const char* const k[up::MAKERS] = { "", "FSR 3", "FSR 4", "DLSS", "XeSS" }; return k[m]; }
static string runs() {
    const up::Maker w = up::wanted().maker, r = up::running(); if (w == up::OFF) return {}; const char* why = up::why_not(w); if (!why) return r == w ? filled(tr("%1 is running."), title_of(w)) : string();
    return tr(reason(w)) + (on() ? "  " + filled(tr("FSR 3 runs instead of %1."), title_of(w)) : string());
}
// ---- the pages. "up:" all makers, "up:3" one of them (by its number); what a line does begins with "up." and the number
static const up::Maker kFetched[] = { up::DLSS, up::FSR4, up::XESS }; static bool absent(up::Maker m) {                                       // not in this build, or not in this game's table of settings: then there is nothing to fetch it for
    const char* w = up::why_not(m); if (w && !strcmp(w, "absent")) return true; pc::Row r; if (!pc::row("upscaling", r)) return false; for (auto& c : r.choices) if (c.value == kWords[m]) return false; return true;
}
static bool only_windows(up::Maker m) { const char* w = up::why_not(m); return w && !strcmp(w, "linux"); } static bool any_card() { static const bool a = getenv("TMX_UPSCALERS_ANY") != nullptr; return a; }      // for tests: the way of the files of a maker whose card is not here
static bool wrong_card(up::Maker m) { return !up::card_can(m) && !(any_card() && !only_windows(m)); }
static bool busy(const up::Fetching& f) { return f.state == up::Fetch::ASKING || f.state == up::Fetch::LICENCE || f.state == up::Fetch::RUNNING; }
static string percent(const up::Fetching& f) { return std::to_string(f.all ? f.done * 100 / f.all : 0) + " %"; }
// The licence in pages that fit into the text below the lines; the type of the game's menus has the letters of Western Europe only
static int text_lines = 2; static bool capitals, several_programs; static size_t licence_at;                                              // which page is shown; begins anew with another licence
static const std::vector<string>& licence_pages() {
    static string was; static std::vector<string> v; const string t = up::licence(); if (t == was) return v; was = t; v.clear(); licence_at = 0; string plain; auto gap = [&](const char* g) { while (!plain.empty() && plain.back() == ' ') plain.pop_back(); if (!plain.empty()) plain += g; };
    for (size_t i = 0; i < t.size(); i++) {
        const unsigned char c = (unsigned char)t[i]; if (c == '\n') { gap("  "); continue; } if (c <= ' ') { if (!plain.empty() && plain.back() != ' ') plain += ' '; continue; } if (c < 0x80) { plain += (char)c; continue; } if (c >= 0xC2 && c <= 0xC3 && i + 1 < t.size()) { plain += (char)c; plain += t[++i]; continue; }
        if (c == 0xE2 && i + 2 < t.size() && (unsigned char)t[i + 1] == 0x80) { const unsigned char x = (unsigned char)t[i + 2]; plain += x <= 0x95 && x >= 0x90 ? "-" : x == 0x98 || x == 0x99 ? "'" : x == 0x9C || x == 0x9D ? "\"" : x == 0xA2 ? "-" : x == 0xA6 ? "..." : " "; i += 2; continue; } if (c >= 0xC0) plain += ' '; }
    // two lines are shown (or as many as the game's menu has room for: Outside::text_lines), each about 100 small letters wide; capitals and signs are wider. Room is left, so that no word is ever lost at the end
    auto line = [&](size_t from) { float w = 0; size_t end = from; for (size_t i = from; i < plain.size(); i++) { const unsigned char c = (unsigned char)plain[i]; if (plain[i] == ' ') end = i; w += (c & 0xC0) == 0x80 ? 0 : (c >= 'A' && c <= 'Z') || capitals ? 1.4f : 1; if (w > 88) return end > from ? end : i; } return plain.size(); };
    for (size_t at = 0; at < plain.size();) { const auto next = [&](size_t k) { while (k < plain.size() && plain[k] == ' ') k++; return k; }; size_t two = line(at); for (int k = 1; k < text_lines; k++) two = line(next(two)); v.push_back(plain.substr(at, two - at)); while (!v.back().empty() && v.back().back() == ' ') v.back().pop_back(); at = next(two); } return v;
}
static string trouble(const up::Pack& p, const char* t) { const string x = t ? t : ""; return x == "net" ? filled(tr("%1's page cannot be reached. Try again later."), p.owner) : x == "build" ? tr("The connector for it could not be made on this PC. More is in the log.") : x == "disk" ? tr("The files cannot be written. Is there room on the drive?") : tr("What came was not the right file. Nothing was kept."); }
static const char* address(up::Maker m) { return m == up::DLSS ? "github.com/NVIDIA/DLSS" : m == up::FSR4 ? "github.com/GPUOpen-LibrariesAndSDKs" : "github.com/intel/xess"; }
static More page(const string& id) {
    More p; const up::Fetching f = up::fetching(); if (id == "up:") {
        p.title = "UPSCALING DOWNLOADS"; for (up::Maker m : kFetched) if (!absent(m)) { const up::Pack& k = *up::pack(m); const up::Here h = up::here(m); const bool other = wrong_card(m) && h == up::Here::NOT; MoreLine l{ "up:" + std::to_string(m), m == up::FSR4 ? "AMD " + tr("FSR 4 (Beta)") : string(k.title), "", other, "" };
            l.value = other ? tr(only_windows(m) ? "Not on Linux" : "Not for this card") : busy(f) && f.maker == m ? f.state == up::Fetch::LICENCE ? tr("Licence") : percent(f) : h == up::Here::READY ? tr("Installed") : h == up::Here::NEW ? tr("Restart needed") : h == up::Here::GOING ? tr("Goes at restart") : megabytes(k.bytes);
            l.hint = other ? tr(reason(m)) : m == up::DLSS ? tr("For GeForce RTX cards. An optional download from NVIDIA.") : m == up::FSR4 ? tr("For Radeon RX 6000 and newer. Beta: not tried on a Radeon yet. Please try it, and send a report (SYSTEM, SAVE A REPORT).") : tr("For most cards, best on Intel Arc. An optional download from Intel."); p.lines.push_back(l); }
        p.lines.push_back({ "", "FSR 3", tr("Built in"), true, tr("Needs no download and works with every card.") }); return p; }
    const up::Maker m = (up::Maker)std::clamp(atoi(id.c_str() + 3), 0, (int)up::MAKERS - 1); const up::Pack* k = up::pack(m); if (!k) return p; const string n = std::to_string(m); const up::Here h = up::here(m); p.title = string(k->title) + " " + k->version; const bool mine = f.maker == m;
    if (mine && f.state == up::Fetch::LICENCE) {
        const auto& t = licence_pages(); const string ask = filled(tr("Do you accept the licence of %1 for %2? Only then the download begins."), k->owner, k->title); if (licence_at >= t.size()) licence_at = 0;
        p.lines = { { "up.no" + n, "NO, GO BACK", "", false, ask }, { "up.page" + n, "READ THE LICENCE", std::to_string(licence_at + 1) + " / " + std::to_string(t.size()), false, t.empty() ? string() : t[licence_at] }, { "up.read" + n, "READ IT IN A WINDOW", "", false, tr("Opens the licence as a text file.") }, { "up.yes" + n, "ACCEPT AND DOWNLOAD", megabytes(k->bytes), false, ask } }; p.focus = 1; return p; }
    if (mine && (f.state == up::Fetch::ASKING || f.state == up::Fetch::RUNNING)) { p.lines = { { "up.stop" + n, "STOP", percent(f), false, f.state == up::Fetch::ASKING ? tr("The licence is on its way.") : filled(tr(several_programs ? "%1 comes from %2. Stay in this menu until it is done." : "%1 comes from %2. You can play on meanwhile."), k->title, address(m)) } }; return p; }
    if (h == up::Here::NEW) { const string t = filled(tr("%1 is here. After a restart it can be chosen under \"Upscaling\"."), k->title); p.lines = { { "up.restart", "RESTART NOW", "", false, t }, { "<", "LATER", "", false, t }, { "up.away" + n, "REMOVE", megabytes(k->bytes), false, tr("Deletes the files again.") } }; return p; }
    if (h == up::Here::GOING) { const string t = tr("It is taken away when the game starts the next time."); p.lines = { { "up.restart", "RESTART NOW", "", false, t }, { "up.keep" + n, "KEEP IT AFTER ALL", "", false, t } }; return p; }
    if (h == up::Here::READY) { const char* w = up::why_not(m); const string t = w ? tr(reason(m)) : up::running() == m ? filled(tr("%1 is running."), title_of(m)) : tr("Installed. Choose it under \"Upscaling\"."); p.lines = { { "", "STATUS", w ? tr("Cannot run") : up::running() == m ? tr("Running") : tr("Installed"), true, t }, { "up.away" + n, "REMOVE", megabytes(k->bytes), false, tr("Deletes the files again.") } }; p.focus = 1; return p; }
    string t = filled(tr("Comes from %1, the maker's own page. First you see its licence; nothing else is downloaded before you accept it."), address(m)); if (mine && f.state == up::Fetch::STOPPED) t = tr("Stopped. Nothing was kept.") + "  " + t; if (mine && f.state == up::Fetch::FAILED) t = trouble(*k, f.trouble);
    const bool other = busy(f); if (wrong_card(m)) t = tr(reason(m)); else if (other) t = tr("Another download is not finished yet."); p.lines = { { "up.get" + n, "DOWNLOAD", megabytes(k->bytes), wrong_card(m) || other, t }, { "<", "GO BACK", "", false, t } }; return p;
}
static void open_text(const std::wstring& w) {
#ifdef _WIN32
    ShellExecuteW(nullptr, L"open", L"notepad.exe", (L"\"" + w + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
#else
    std::wstring p = w; std::replace(p.begin(), p.end(), L'\\', L'/'); ShellExecuteW(nullptr, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#endif
}
static string ok(const string& id) {                                   // see Outside::more_ok
    if (id == "up:" || id.starts_with("up:")) return id; if (id == "up.restart") return "?"; const up::Maker m = (up::Maker)(id.back() - '0'); const up::Pack* k = up::pack(m); if (!k) return "";
    if (id.starts_with("up.get")) { if (!wrong_card(m) && !busy(up::fetching())) { log("menus: the player asks for %s", k->title); up::ask(m); } } else if (id.starts_with("up.yes")) { log("menus: the player accepts the licence of %s", k->title); up::accept(); } else if (id.starts_with("up.no")) { log("menus: the player does not accept the licence of %s", k->title); up::stop_fetching(); return "<"; } else if (id.starts_with("up.page")) { const size_t all = licence_pages().size(); licence_at = all ? (licence_at + 1) % all : 0; } else if (id.starts_with("up.stop")) up::stop_fetching(); else if (id.starts_with("up.keep")) up::keep_it(m);
    else if (id.starts_with("up.read")) { const string f = k->licence; const std::wstring w = up::folder_of(*k) + std::wstring(f.begin(), f.end()); if (!GetEnvironmentVariableW(L"TMX_HIDDEN_WINDOW", nullptr, 0)) open_text(w); }
    else if (id.starts_with("up.away")) { if (up::take_away(m) && pc::value("upscaling") == kWords[m]) pc::keep("upscaling", "off"); } return "";      // what is chosen but no longer there would only come back as a surprise with the next download
}
void upscale_into(Outside& o) {
    text_lines = o.text_lines; capitals = o.capitals; several_programs = o.several_programs;
    upscale_rows(); auto was = o.now; o.now = [was](const string& key) { if (key == "upscaling" || key == "upscaling_quality") return runs(); if (key == "dlss_preset") { const up::Truth t = up::model_now(); const string m(1, t.model); return t.forced ? filled(tr("NVIDIA's app has set preset %1 (DLSS Override): this line does nothing until you change it there."), m) : t.model ? filled(tr("Now: preset %1."), m) : string(); } return was ? was(key) : string(); };
    o.more_after = [](const string& key) { std::vector<MoreLine> v; int any = 0; up::Maker one = up::OFF; for (up::Maker m : kFetched) if (!absent(m)) any++, one = m; if (key != (pc::value("upscaling") == "dlss" ? "dlss_preset" : "upscaling_quality") || !any) return v; const up::Fetching f = up::fetching(); v.push_back({ "up:", "UPSCALING DOWNLOADS", busy(f) ? percent(f) : "", false, any == 1 ? filled(tr("%1 is not in this program. It can be downloaded from its maker here, and removed again."), title_of(one)) : tr("DLSS, FSR 4 and XeSS are not in this program. Each can be downloaded from its maker here, and removed again.") }); return v; };
    auto more = o.more; o.more = [more](const string& id, bool match) { return id.starts_with("up:") ? page(id) : more ? more(id, match) : More{}; }; auto more_ok = o.more_ok; o.more_ok = [more_ok](const string& id) { return id.starts_with("up") ? ok(id) : more_ok ? more_ok(id) : string(); };
    auto news = o.more_news; o.more_news = [news] { const up::Fetching f = up::fetching(); return (news ? news() : 0u) * 100003u + (unsigned)f.state * 1009u + (unsigned)f.maker * 131u + (unsigned)(f.all ? f.done * 100 / f.all : 0); };
}
}
