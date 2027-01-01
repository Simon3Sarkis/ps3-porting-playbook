#include "menu_extras.h"
#include "menu_texts.h"
#include "../../launcher/src/bring_saves.h"
#include "../../launcher/src/report.h"
#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <windows.h>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
namespace tmx::rt { void log(const char* format, ...); }
namespace tmx::rt::menus {
using std::string; using std::vector; namespace fs = std::filesystem; using ui::OldSave;
namespace {
std::mutex m; fs::path user; vector<OldSave> found; vector<ui::ReportPart> parts; string wrong, saved; fs::path report; bool working = false; std::atomic<unsigned> news{ 1 };      // m guards all of it
void look_for_saves() { std::thread([] { fs::path u; { std::lock_guard l(m); u = user; } auto v = ui::old_saves_of(u); std::lock_guard l(m); found = std::move(v); news++; }).detach(); }      // a drive may have to wake up
void look_at_report() { { std::lock_guard l(m); if (working) return; working = true; parts.clear(); saved.clear(); wrong.clear(); } std::thread([] { fs::path u; { std::lock_guard l(m); u = user; } wchar_t b[32768]; GetModuleFileNameW(nullptr, b, 32768); auto v = ui::report_parts(u.parent_path(), fs::path(b).parent_path()); std::lock_guard l(m); parts = std::move(v); working = false; news++; }).detach(); }
void write_report() { { std::lock_guard l(m); if (working || parts.empty()) return; working = true; } std::thread([] { fs::path u, out; vector<ui::ReportPart> v; { std::lock_guard l(m); u = user; v = parts; } string e = ui::report_save(v, u.parent_path() / "reports", out); std::lock_guard l(m); wrong = e; if (e.empty()) report = out, saved = ui::utf8(out.filename()); log("menus: %s", e.empty() ? "a report is saved" : "the report cannot be written"); working = false; news++; }).detach(); }
string about(const OldSave& s) { string t = s.story >= 0 ? filled(tr("Story: %1."), std::to_string(s.story) + "%") : ""; if (s.won) t += (t.empty() ? "" : "  ") + filled(tr("Trophies: %1."), std::to_string(s.won)); return t; }
string size_here(uint64_t n) { string t = ui::size_of(n); if (language() == FRENCH) if (size_t a = t.rfind(' '); a != string::npos) t = t.substr(0, a) + (t[a + 1] == 'K' ? " Ko" : " Mo"); return t; }
int number_in(const string& id) { return atoi(id.c_str() + id.find(':') + 1); }
More page(const string& id, bool match) {
    More p; std::lock_guard l(m);
    if (id == "saves") {
        p.title = "SAVED GAMES"; for (size_t i = 0; i < found.size(); i++) p.lines.push_back({ "ask:" + std::to_string(i), filled(tr("SAVED GAME %1"), std::to_string(i + 1)), ui::day_of(found[i].written), false, about(found[i]) + "  " + tr(found[i].won ? "It is copied, and your trophies with it. Nothing in RPCS3 is moved or changed." : "It is copied. Nothing in RPCS3 is moved or changed.") });
        if (OldSave own; ui::own_save(user, own)) p.lines.push_back({ "", "YOUR SAVED GAME HERE", ui::day_of(own.written), true, about(own) }); if (found.empty()) p.lines.push_back({ "", "NOTHING WAS FOUND", "", true, "" });
        if (!wrong.empty()) for (auto& x : p.lines) x.hint = tr(wrong);
    } else if (id.starts_with("ask:")) {
        const size_t i = (size_t)number_in(id); OldSave own; const bool have = ui::own_save(user, own); p.title = "USE THIS SAVED GAME?"; p.asks = true; string h = have ? filled(tr("Your saved game of %1 here is kept as a copy. The game restarts."), ui::day_of(own.written)) : tr("The game restarts with it."); if (match) h += "  " + tr("This match is lost with it."); if (i < found.size()) h = ui::day_of(found[i].written) + ".  " + about(found[i]) + "  " + h;
        p.lines = { { "yes:" + std::to_string(i), "YES", "", false, h }, { "no", "NO", "", false, h } }; p.focus = have || match ? 1 : 0;
    } else if (id == "report") {
        p.title = "SAVE A REPORT"; const string h = tr("One file for somebody who helps: the parts below. Without names, folders and numbers of devices. Nothing is sent.");
        if (saved.empty()) p.lines.push_back({ "write", working ? "ONE MOMENT" : "SAVE THE REPORT", "", working, wrong.empty() ? h : tr(wrong) }); else p.lines.push_back({ "show", "OPEN THE FOLDER", "", false, filled(tr("Saved: %1, in the folder \"reports\" of the game. Nothing was sent."), saved) });
        for (auto& x : parts) p.lines.push_back({ "", x.what, size_here(x.text.size()), true, h });
    } return p;
}
string ok(const string& id) {                                         // what a line does: "" it stays here, "<" one page back, "=" the game restarts, else the page that opens
    if (id == "saves") { { std::lock_guard l(m); wrong.clear(); } look_for_saves(); return id; } if (id == "report") { look_at_report(); return id; } if (id.starts_with("ask:")) return id; if (id == "no") return "<";
    if (id == "write") { write_report(); return ""; } if (id == "show") { std::wstring x; { std::lock_guard l(m); x = L"/select,\"" + fs::path(report).make_preferred().wstring() + L"\""; } if (!GetEnvironmentVariableW(L"TMX_HIDDEN_WINDOW", nullptr, 0)) ShellExecuteW(nullptr, L"open", L"explorer.exe", x.c_str(), nullptr, SW_SHOWNORMAL); return ""; }
    if (id.starts_with("yes:")) { OldSave s; fs::path u; { std::lock_guard l(m); const size_t i = (size_t)number_in(id); if (i >= found.size()) return "<"; s = found[i]; u = user; } string e = ui::bring(s, u); { std::lock_guard l(m); wrong = e; news++; } log("menus: a saved game from RPCS3 %s", e.empty() ? "lies ready, the game restarts" : "cannot be brought over"); return e.empty() ? "=" : "<"; }
    return "";
}
}
void extras_into(Outside& o, const fs::path& u, bool set_up) {
    { std::lock_guard l(m); user = u; std::error_code e; if (user.is_relative()) user = fs::absolute(user, e); } if (set_up) look_for_saves();
    o.more_on_system = [set_up] { vector<MoreLine> v; std::lock_guard l(m); if (set_up && !found.empty()) v.push_back({ "saves", "SAVED GAMES FROM RPCS3", "", false, tr(std::any_of(found.begin(), found.end(), [](auto& s) { return s.won > 0; }) ? "Brings a saved game and your trophies over from your RPCS3. They are copied, nothing there is changed." : "Brings a saved game over from your RPCS3. It is copied, nothing there is changed.") }); v.push_back({ "report", "SAVE A REPORT", "", false, tr("Logs and settings in one file, for somebody who helps. You see what is in it, and nothing is sent.") }); return v; };
    o.more = page; o.more_ok = ok; o.more_news = [] { return news.load(); };
}
}
