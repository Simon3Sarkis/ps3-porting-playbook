// See launcher_channel.h. One JSON object a line, both ways. The game says "hello", then what it has; the launcher answers "quiet" (it shows the messages) and may send a list with rules for memory, which a port with the
// console's own trophies does not need.
#include "launcher_channel.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <mutex>
#include <thread>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif
namespace tmx::channel {
using std::string;
static constexpr size_t LONGEST = 1 << 20;                            // a line that is longer is not for us (the launcher has the same limit)
static constexpr int AGAIN = 2000, SELDOM = 15000, TRIES = 30;        // milliseconds between two looks for the launcher; after so many without an answer it is looked for less often

// ---- the line itself: opened, a step, closed. step() waits until something came, something went out or wake() was called
#ifdef _WIN32
class Line {
public: bool refused = false;                                         // the name itself is not taken
private:
    HANDLE pipe = INVALID_HANDLE_VALUE, woken = CreateEventW(nullptr, FALSE, FALSE, nullptr); OVERLAPPED in{}, out{}; char room[16384]; string going; bool reads = false, writes = false;
    static std::wstring name(const string& s) { std::wstring w; for (char c : s) { if ((unsigned char)c < 32 || (unsigned char)c > 126) return L""; w += (wchar_t)c; } const std::wstring local = L"\\\\.\\pipe\\"; if (!w.compare(0, local.size(), local)) w.erase(0, local.size()); if (w.empty() || w.size() > 200 || w.find(L'/') != w.npos) return L"";
        for (size_t a = 0; a <= w.size();) { const size_t b = std::min(w.find(L'\\', a), w.size()); if (w.substr(a, b - a).find_first_not_of(L". ") == w.npos) return L""; a = b + 1; } return local + w; }      // only a pipe of this PC, whatever stands in the environment: no part of the name is empty or made of dots, which would lead out of \\.\pipe
public:
    Line() { in.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr); out.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr); }
    bool open(const string& session) {
        const std::wstring w = name(session); refused = w.empty(); if (refused) return false;
        for (int i = 0; i < 5; i++) { pipe = CreateFileW(w.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr); if (pipe != INVALID_HANDLE_VALUE) return true; if (GetLastError() != ERROR_PIPE_BUSY) return false; WaitNamedPipeW(w.c_str(), 200); } return false;
    }
    void close() { if (pipe == INVALID_HANDLE_VALUE) return; CancelIoEx(pipe, nullptr); DWORD n; if (reads) GetOverlappedResult(pipe, &in, &n, TRUE); if (writes) GetOverlappedResult(pipe, &out, &n, TRUE); reads = writes = false; going.clear(); CloseHandle(pipe); pipe = INVALID_HANDLE_VALUE; }
    bool step(string& came, string& goes, int ms) {                   // false: the line is gone
        DWORD n = 0; auto fine = [] { return GetLastError() == ERROR_IO_PENDING; };
        if (!reads) { ResetEvent(in.hEvent); if (!ReadFile(pipe, room, sizeof room, nullptr, &in) && !fine()) return false; reads = true; }
        if (!writes && !goes.empty()) { going.swap(goes); goes.clear(); ResetEvent(out.hEvent); if (!WriteFile(pipe, going.data(), (DWORD)going.size(), nullptr, &out) && !fine()) return false; writes = true; }
        HANDLE h[3] = { in.hEvent, woken, out.hEvent }; WaitForMultipleObjects(writes ? 3 : 2, h, FALSE, ms < 0 ? INFINITE : (DWORD)ms);
        if (writes && WaitForSingleObject(out.hEvent, 0) == WAIT_OBJECT_0) { writes = false; if (!GetOverlappedResult(pipe, &out, &n, FALSE) || n != going.size()) return false; going.clear(); }
        if (WaitForSingleObject(in.hEvent, 0) == WAIT_OBJECT_0) { reads = false; if (!GetOverlappedResult(pipe, &in, &n, FALSE)) return false; came.append(room, n); } return true;
    }
    void wake() { SetEvent(woken); } void rest(int ms) { WaitForSingleObject(woken, (DWORD)ms); }
};
#else
class Line {
public: bool refused = false;
private:
    int s = -1, bell[2] = { -1, -1 }; void quiet() { char b[64]; while (read(bell[0], b, sizeof b) > 0) {} }
public:
    Line() { if (!pipe(bell)) for (int f : bell) fcntl(f, F_SETFL, O_NONBLOCK), fcntl(f, F_SETFD, FD_CLOEXEC); }
    bool open(const string& session) {
        sockaddr_un a{}; a.sun_family = AF_UNIX; refused = session.empty() || session[0] != '/' || session.size() >= sizeof a.sun_path; if (refused) return false; std::copy(session.begin(), session.end(), a.sun_path); s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0); if (s < 0) return false;
        if (connect(s, (sockaddr*)&a, sizeof a)) { close(); return false; } fcntl(s, F_SETFL, O_NONBLOCK); return true;
    }
    void close() { if (s >= 0) ::close(s); s = -1; }
    bool step(string& came, string& goes, int ms) {
        pollfd p[2] = { { s, (short)(POLLIN | (goes.empty() ? 0 : POLLOUT)), 0 }, { bell[0], POLLIN, 0 } }; poll(p, 2, ms); if (p[1].revents) quiet();
        if (p[0].revents & POLLOUT) { ssize_t n = send(s, goes.data(), goes.size(), MSG_NOSIGNAL); if (n > 0) goes.erase(0, (size_t)n); else if (errno != EAGAIN && errno != EINTR) return false; }
        if (p[0].revents & (POLLIN | POLLHUP | POLLERR)) { char b[16384]; ssize_t n = recv(s, b, sizeof b, 0); if (n > 0) came.append(b, (size_t)n); else if (!n || (errno != EAGAIN && errno != EINTR)) return false; } return true;
    }
    void wake() { char c = 0; (void)!write(bell[1], &c, 1); } void rest(int ms) { pollfd p{ bell[0], POLLIN, 0 }; poll(&p, 1, ms); quiet(); }
};
#endif

// ---- what is to be told. A trophy is told again after every break: whether a line that was written has also been read, nobody knows, and the launcher keeps each number once
struct Told { enum Kind { TROPHY, SAVE, CASUAL } kind; uint32_t number; bool earlier; uint64_t frame; string word; bool sent; };
static std::mutex guard; static std::vector<Told> told; static Setup who; static string session; static std::thread* talker; static std::atomic<bool> running, on_line, shows; static Line* line; static std::chrono::steady_clock::time_point began;
static uint64_t frame() { static const bool once = (began = std::chrono::steady_clock::now(), true); (void)once; return (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count() * 60 / 1000; }      // the paper counts pictures; the port's rate is free, so these are sixtieths of a second
static string in_quotes(const string& s) { string o = "\""; static const char hex[] = "0123456789abcdef"; for (char c : s) if (c == '"' || c == '\\') { o += '\\'; o += c; } else if ((unsigned char)c < 32) { o += "\\u00"; o += hex[c >> 4]; o += hex[c & 15]; } else o += c; return o + '"'; }
static string text_of(const Told& t) {
    if (t.kind == Told::TROPHY) return (t.word.empty() ? "{\"t\":\"native\",\"id\":" + std::to_string(t.number) : "{\"t\":\"event\",\"name\":" + in_quotes(t.word)) + (t.earlier ? ",\"earlier\":true}\n" : ",\"frame\":" + std::to_string(t.frame) + "}\n");
    if (t.kind == Told::SAVE) return "{\"t\":\"save_loaded\",\"frame\":" + std::to_string(t.frame) + "}\n"; return "{\"t\":\"casual\",\"reason\":" + in_quotes(t.word) + "}\n";
}
static string hello() { return "{\"t\":\"hello\",\"sdk\":1,\"console\":" + in_quotes(who.console) + ",\"memory\":false" + (who.game.empty() ? "" : ",\"game\":" + in_quotes(who.game)) + (who.version.empty() ? "" : ",\"version\":" + in_quotes(who.version)) + "}\n"; }
static string names() {                                                // "native_list". Their points are made from an Xbox 360's: up to 10 are 5, up to 25 are 10, up to 50 are 25, more are 50
    if (who.names.empty()) return ""; string s = "{\"t\":\"native_list\",\"achievements\":[", between; for (auto& n : who.names) { s += between + "{\"id\":" + std::to_string(n.number) + ",\"title\":" + in_quotes(n.title) + ",\"description\":" + in_quotes(n.detail) + ",\"gamerscore\":" + std::to_string(n.points <= 5 ? 10 : n.points * 2) + "}"; between = ","; } return s + "]}\n";
}
static string news() { std::lock_guard l(guard); string s; for (auto& t : told) if (!t.sent) { t.sent = true; s += text_of(t); } return s; }
static void say(const string& s) { if (who.say) who.say(s.c_str()); }
string word_of(const string& s, const string& key) {
    int depth = 0; bool wants = false; size_t i = 0; auto read = [&](string& o) { for (i++; i < s.size() && s[i] != '"'; i++) if (s[i] == '\\' && i + 1 < s.size()) o += s[++i]; else o += s[i]; return i < s.size(); };
    for (; i < s.size(); i++) switch (s[i]) {
        case '"': { string w; if (!read(w)) return ""; if (depth != 1) break; if (wants) return w; size_t k = i + 1; while (k < s.size() && (s[k] == ' ' || s[k] == '\t')) k++; if (k < s.size() && s[k] == ':') { wants = w == key; i = k; } break; }
        case '{': case '[': depth++; if (depth > 1) wants = false; break; case '}': case ']': depth--; break; case ',': if (depth == 1) wants = false; break; default: break; }
    return "";
}
static void heard(const string& s, string& answer) {
    const string t = word_of(s, "t"); if (t == "quiet") { if (!shows.exchange(true)) say("the launcher shows the messages"); } else if (t == "list") answer += "{\"t\":\"list_ok\",\"rules\":0,\"boards\":0,\"presence\":false}\n";      // no memory of the console is read here
}
static void talk() {
    for (int misses = 0; running;) {
        if (!line->open(session)) { if (!misses++) say(line->refused ? "the launcher has named its line in a way that is not taken here: it does not hear of trophies" : "the launcher does not answer yet"); line->rest(misses < TRIES ? AGAIN : SELDOM); continue; }
        misses = 0; string came, goes = hello() + names(), answer; { std::lock_guard l(guard); for (auto& t : told) if (t.kind == Told::TROPHY) t.sent = false; } on_line = true; say("connected with the launcher"); bool skip = false;
        while (running) {
            goes += news(); if (!line->step(came, goes, -1)) break;
            for (size_t e; (e = came.find('\n')) != string::npos; came.erase(0, e + 1)) { if (!skip) heard(came.substr(0, e), answer); skip = false; } if (came.size() > LONGEST) { came.clear(); skip = true; } goes += answer; answer.clear(); }
        on_line = false; shows = false; line->close(); if (running) { say("the launcher has gone"); line->rest(200); }
    }
}
bool start(const Setup& s) {
    const char* e = getenv("RL_SESSION"); if (!e || !*e || running) return false; who = s; session = e; if (!line) line = new Line; running = true; talker = new std::thread(talk); return true;
}
static void add(Told t) { if (const char* e = getenv("RL_SESSION"); !running && (!e || !*e)) return; t.frame = frame(); { std::lock_guard l(guard); if (t.kind == Told::TROPHY) for (auto& o : told) if (o.kind == Told::TROPHY && o.number == t.number && o.word == t.word) return; if (t.kind == Told::CASUAL) for (auto& o : told) if (o.kind == Told::CASUAL && o.word == t.word) return; told.push_back(std::move(t)); } if (running) line->wake(); }
void trophy(uint32_t number, bool earlier) { add({ Told::TROPHY, number, earlier, 0, {}, false }); } void event(const string& name, bool earlier) { add({ Told::TROPHY, 0, earlier, 0, name, false }); } void save_loaded() { add({ Told::SAVE, 0, false, 0, {}, false }); } void casual(const char* reason) { add({ Told::CASUAL, 0, false, 0, reason, false }); }
bool connected() { return on_line; } bool shows_messages() { return on_line && shows; }
void stop() { if (!running.exchange(false)) return; line->wake(); talker->join(); delete talker; talker = nullptr; std::lock_guard l(guard); told.clear(); shows = false; }
}
