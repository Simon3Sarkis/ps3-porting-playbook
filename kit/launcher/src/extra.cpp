#include "extra.h"
#include "one_folder.h"
#include "options.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <map>
#include <mutex>
#include <windows.h>
namespace tmx::ui {
std::function<bool()> extra_added;
static bool ends(const std::wstring& a, const wchar_t* b) { const size_t n = wcslen(b); return a.size() > n && !_wcsicmp(a.c_str() + a.size() - n, b); }
static std::string in_a_row(const std::vector<std::string>& v) { std::string s; for (size_t i = 0; i < v.size(); i++) s += (i ? i + 1 == v.size() ? " and " : ", " : "") + v[i]; return s; }
std::string content_of(const fs::path& p, uint64_t* should) {
    char h[0x60]{}; FILE* f = _wfopen(far_name(p).c_str(), L"rb"); if (!f) return {}; const bool whole = fread(h, 1, sizeof h, f) == sizeof h; fclose(f); if (whole && should) { *should = 0; for (int i = 0; i < 8; i++) *should = *should << 8 | (uint8_t)h[0x18 + i]; } return whole && !memcmp(h, "\x7fPKG", 4) ? std::string(h + 0x30, strnlen(h + 0x30, 0x30)) : std::string();
}
static Extra look(const fs::path& given, const std::function<bool()>& stop, int deep) {
    Extra x; const auto& want = game_file().extra; std::error_code e; if (!want.there() || given.empty()) return x; const fs::path top = fs::is_regular_file(given, e) ? given.parent_path() : given; const ULONGLONG start = GetTickCount64();
    std::vector<fs::path> now{ top }, next; std::map<std::string, fs::path> licences; std::map<size_t, Extra::Pack> packs; std::map<size_t, bool> cut; int folders = 0; bool other = false;
    for (int depth = 0; !now.empty() && depth < deep; depth++, now.swap(next), next.clear()) for (auto& d : now) {
        if (++folders > 5000 || GetTickCount64() - start > 8000 || (stop && stop())) { next.clear(); break; } std::vector<Entry> v; list_folder(d, v);
        for (auto& n : v) { const fs::path at = d / n.name; if (n.folder()) { bool no = false; for (const wchar_t* w : { L"PS3_GAME", L"PS3_UPDATE", L"PS3_EXTRA", L"$RECYCLE.BIN", L"Windows", L"dev_flash", L"dev_hdd1", L"cache" }) no |= !_wcsicmp(n.name.c_str(), w); if (!no) next.push_back(at); continue; } if (n.away()) continue;
            if (n.bytes == want.bytes && x.program.empty()) { if (sha1_of(at) == want.sha1) x.program = at; else other = true; }
            else if (ends(n.name, L".pkg")) { uint64_t should = 0; const std::string id = content_of(at, &should); for (size_t i = 0; i < want.packages.size(); i++) if (want.packages[i].id == id) { if (should != n.bytes) cut[i] = true; else packs.try_emplace(i, Extra::Pack{ i, at, {}, n.bytes }); } }
            else if (ends(n.name, L".rap") && n.bytes == 16) licences.try_emplace(utf8(at.stem()), at); } }
    for (auto& [i, p] : packs) cut.erase(i); std::vector<std::string> good, bare, torn; for (auto& [i, b] : cut) torn.push_back(want.packages[i].title); const std::string half = torn.empty() ? "" : ". " + in_a_row(torn) + (torn.size() > 1 ? " are" : " is") + " not complete: get the package again"; for (auto& [i, p] : packs) { auto l = licences.find(want.packages[i].id); if (l == licences.end()) { bare.push_back(want.packages[i].title); continue; } p.licence = l->second; x.packs.push_back(p); good.push_back(want.packages[i].title); }
    x.any = !x.program.empty() || !packs.empty() || other || !torn.empty(); if (!x.any) { x.message = extra_added && extra_added() ? "Added already. Nothing is needed here." : "Not found here. The game is installed without it."; return x; }
    if (!x.program.empty() && !good.empty()) { x.message = in_a_row(good) + (bare.empty() ? "" : ". Without " + in_a_row(bare) + ": the licence file (.rap) is missing") + half; return x; }
    std::vector<std::string> lacks; if (x.program.empty()) lacks.push_back(other ? "the updated program of the game that lies there is another version" : "the updated program of the game is missing"); if (packs.empty() && torn.empty()) lacks.push_back("no package (.pkg) is there"); else if (good.empty() && !packs.empty()) lacks.push_back("the licence files (.rap) are missing");
    x.message = lacks.empty() ? half.substr(2) + "." : want.title + ": " + in_a_row(lacks) + half + "."; x.help = want.about; return x;
}
Extra look_extra(const fs::path& where, const std::function<bool()>& stop, int deep) {
    static std::mutex m; static std::map<fs::path, std::pair<ULONGLONG, Extra>> known; { std::lock_guard l(m); if (auto i = known.find(where); i != known.end() && GetTickCount64() - i->second.first < 20000) return i->second.second; }
    Extra x = look(where, stop, deep); if (!stop || !stop()) { std::lock_guard l(m); known[where] = { GetTickCount64(), x }; } return x;
}
fs::path near_extra(const fs::path& home) {
    if (!game_file().extra.there()) return {}; const ULONGLONG t0 = GetTickCount64(); auto late = [&] { return GetTickCount64() - t0 > 3000; }; if (look_extra(home, late, 4).any) return home; const fs::path up = folder_above(home); return !up.empty() && look_extra(up, late, 3).any ? up : fs::path();
}
std::string check_extra(const Extra& x, setup::StepContext& c) {
    uint64_t all = 1, done = 0; for (auto& p : x.packs) all += p.bytes;
    for (auto& p : x.packs) {
        const std::string& title = game_file().extra.packages[p.which].title; c.Detail(title); Package k; const bool head = read_package(p.at, k); const std::string sum = sha1_of(p.at, [&](uint64_t n) { c.Progress((double)(done + n) / (double)all); return !c.Cancelled(); }, 32); if (c.Cancelled()) return "Stopped.";
        if (!head || sum != k.sum) return title + " is damaged: what is in it does not match its own checksum. Get the package again. Or take it out of the folder and press \"Look again\": then the game is installed without it. (" + utf8(p.at.filename()) + ")"; done += p.bytes; }
    c.Progress(1); return {};
}
// What was unpacked is remembered file by file: one that is gone or has another size since is unpacked again
static std::string listed_in(const fs::path& d, uint64_t bytes) { std::string s = std::to_string(bytes) + "\n"; std::error_code e; std::vector<std::string> v; for (auto& f : fs::recursive_directory_iterator(d, e)) if (f.is_regular_file(e)) v.push_back(std::to_string(f.file_size(e)) + " " + utf8(f.path().lexically_relative(d).generic_wstring()) + "\n"); std::sort(v.begin(), v.end()); for (auto& l : v) s += l; return s; }
static bool still_there(const std::string& note, const fs::path& game, uint64_t bytes) {
    size_t a = note.find('\n'); if (a == note.npos || note.substr(0, a) != std::to_string(bytes)) return false; int n = 0; for (a++; a < note.size(); n++) { const size_t b = std::min(note.find('\n', a), note.size()), k = note.find(' ', a); if (k >= b) return false; std::error_code e; if (fs::file_size(game / fs::u8path(note.substr(k + 1, b - k - 1)), e) != strtoull(note.c_str() + a, nullptr, 10) || e) return false; a = b + 1; } return n > 0;
}
std::string add_extra(const Tools& t, const Extra& x, const fs::path& rpcs3, setup::StepContext& c) {
    const auto& want = game_file().extra; const auto* of = game_file().extra_program(); if (!x.ok() || !of) return {}; std::error_code e; const fs::path kept = kept_extra(t), game = t.data / "user/dev_hdd0/game" / title_id(), rights = t.data / "user/dev_hdd0/home/00000001/exdata";
    if (rpcs3.empty()) return want.title + ": they are still in their packages, and only RPCS3 can unpack them. Choose your rpcs3.exe, not a folder with decrypted files."; fs::create_directories(kept.parent_path(), e); fs::create_directories(rights, e); if (e) return "Couldn't write below " + utf8(t.data) + ".";
    uint64_t all = 1, done = 0; for (auto& p : x.packs) all += p.bytes;
    for (auto& p : x.packs) {
        const auto& k = want.packages[p.which]; c.Detail(k.title); if (c.Cancelled()) return "Stopped."; const fs::path note = kept.parent_path() / (k.id + ".txt"); std::string was, is;
        if (!read_file(note.wstring(), was) || !still_there(was, game, p.bytes)) {      // what is there already needs not be done again
            fs::path at; struct Part : setup::StepContext { setup::StepContext& c; double from, share; Part(setup::StepContext& c, double f, double s) : c(c), from(f), share(s) {} void Progress(double f) override { c.Progress(from + f * share); } void Detail(std::string) override {} bool Cancelled() const override { return c.Cancelled(); } };
            Part a(c, (double)done / (double)all, 0.7 * (double)p.bytes / (double)all), b(c, a.from + a.share, a.share * 3 / 7); std::string bad = unpack_package(t, rpcs3, p.at, p.bytes, k.title, title_id(), at, a); if (bad.empty()) is = listed_in(at, p.bytes), bad = copy_tree(at, game, b); unpack_over(t); if (!bad.empty()) return bad;
            if (!write_file(note.wstring(), is)) return "Couldn't write below " + utf8(t.data) + "."; }
        const fs::path right = rights / (k.id + ".rap"); fs::copy_file(far_name(p.licence), right, fs::copy_options::overwrite_existing, e); if (e) return "Couldn't copy " + utf8(p.licence) + "."; SetFileAttributesW(right.c_str(), FILE_ATTRIBUTE_NORMAL); done += p.bytes;
    }
    fs::copy_file(far_name(x.program), kept, fs::copy_options::overwrite_existing, e); if (e) return "Couldn't copy " + utf8(x.program) + "."; SetFileAttributesW(kept.c_str(), FILE_ATTRIBUTE_NORMAL); if (sha1_of(kept) != want.sha1) { fs::remove(kept, e); return "The copy of " + utf8(x.program) + " is not like the original. Is the drive all right?"; }      // last of all: from now on it counts
    setup::Log(want.title + ": " + x.message); c.Progress(1); return {};
}
}
