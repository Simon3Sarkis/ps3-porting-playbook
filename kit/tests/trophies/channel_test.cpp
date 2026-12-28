// The channel to RecompLauncher (runtime/src/launcher_channel.cpp) against a pretended launcher in this program: a pipe that is late, breaks, does not read, and says things in pieces.   channel_test
#include "launcher_channel.h"
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>
#include <windows.h>
using std::string; using namespace tmx; static int bad, all;
#define CHECK(x) (all++, (x) ? (void)0 : (void)(bad++, printf("line %d: %s\n", __LINE__, #x)))
template <class F> static bool until(F f, int ms = 6000) { for (int i = 0; i < ms / 5; i++) { if (f()) return true; Sleep(5); } return f(); }
struct Server {                                                       // one place for a game, read with patience
    HANDLE h = INVALID_HANDLE_VALUE; string got; explicit Server(const string& name, DWORD room = 65536) { h = CreateNamedPipeA(("\\\\.\\pipe\\" + name).c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE, PIPE_TYPE_BYTE | PIPE_NOWAIT, 1, room, room, 0, nullptr); }
    ~Server() { close(); } void close() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); h = INVALID_HANDLE_VALUE; }
    bool there() { return until([&] { ConnectNamedPipe(h, nullptr); return GetLastError() == ERROR_PIPE_CONNECTED; }); }
    void read() { char b[4096]; DWORD n; while (ReadFile(h, b, sizeof b, &n, nullptr) && n) got.append(b, n); }
    std::vector<string> lines(size_t want, int ms = 3000) { until([&] { read(); size_t n = 0; for (char c : got) n += c == '\n'; return n >= want; }, ms); std::vector<string> v; for (size_t e; (e = got.find('\n')) != string::npos; got.erase(0, e + 1)) v.push_back(got.substr(0, e)); return v; }
    void say(const string& s) { for (size_t i = 0; i < s.size();) { DWORD n = 0; if (!WriteFile(h, s.data() + i, (DWORD)std::min<size_t>(s.size() - i, 4096), &n, nullptr)) return; if (!n) Sleep(1); i += n; } }
};
static string session(int i) { return "TmxChannelTest-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(i); }
static string heard; static channel::Setup who() { return { "ps3", "1.0.0", "", [](const char* s) { heard += s; heard += '\n'; } }; }
static string without_frame(string s) { if (size_t a = s.find(",\"frame\":"); a != string::npos) { size_t e = a + 9; while (e < s.size() && isdigit((unsigned char)s[e])) e++; s.erase(a, e - a); } return s; }
int main() {
    using namespace channel; _putenv("RL_SESSION="); CHECK(!start(who())); trophy(1, false); save_loaded(); casual("x"); CHECK(!connected() && !shows_messages());      // the launcher did not start the game
    // one line of JSON
    CHECK(word_of("{\"t\":\"quiet\"}", "t") == "quiet"); CHECK(word_of("{ \"a\" : 1 , \"t\" : \"list\", \"b\":2}", "t") == "list"); CHECK(word_of("{\"x\":{\"t\":\"quiet\"},\"t\":\"peek\"}", "t") == "peek"); CHECK(word_of("{\"x\":[{\"t\":\"quiet\"}]}", "t").empty()); CHECK(word_of("{\"a\":\"\\\"t\\\":\\\"quiet\",\"t\":\"x\"}", "t") == "x"); CHECK(word_of("{\"a\":\"t\",\"b\":\"quiet\"}", "t").empty()); CHECK(word_of("{\"t\":5,\"b\":\"quiet\"}", "t").empty());
    for (auto s : { "", "{", "{\"", "{\"t", "{\"t\"", "{\"t\":", "{\"t\":\"", "{\"t\":\"qui", "{\"t\":\"qui\\", "}}}", "]" }) CHECK(word_of(s, "t").empty());
    // the launcher is late: what happens before is kept, in order
    _putenv(("RL_SESSION=\\\\.\\pipe\\" + session(1)).c_str()); CHECK(start(who())); CHECK(!start(who())); trophy(7, true); trophy(9, true); trophy(7, false); save_loaded(); trophy(12, false); Sleep(50); CHECK(!connected());
    { Server s(session(1)); CHECK(s.there()); auto v = s.lines(5); CHECK(v.size() == 5); if (v.size() == 5) { CHECK(v[0] == "{\"t\":\"hello\",\"sdk\":1,\"console\":\"ps3\",\"memory\":false,\"version\":\"1.0.0\"}"); CHECK(v[1] == "{\"t\":\"native\",\"id\":7,\"earlier\":true}"); CHECK(v[2] == "{\"t\":\"native\",\"id\":9,\"earlier\":true}"); CHECK(without_frame(v[3]) == "{\"t\":\"save_loaded\"}" && v[3] != without_frame(v[3])); CHECK(without_frame(v[4]) == "{\"t\":\"native\",\"id\":12}" && v[4] != without_frame(v[4])); }
        CHECK(connected() && !shows_messages()); s.say("{\"t\":\"qu"); Sleep(30); CHECK(!shows_messages()); s.say("iet\"}\n{\"t\":\"list\",\"achievements\":[],\"x\":{\"t\":\"quiet\"}}\nnonsense\n\n{\"t\":\"peek\",\"seq\":1}\n"); CHECK(until([] { return shows_messages(); })); v = s.lines(1); CHECK(v.size() == 1 && v[0] == "{\"t\":\"list_ok\",\"rules\":0,\"boards\":0,\"presence\":false}");
        trophy(12, false); trophy(13, false); casual("te\"st\n"); casual("te\"st\n"); v = s.lines(2); Sleep(60); s.read(); CHECK(v.size() == 2 && s.got.empty()); if (v.size() == 2) { CHECK(without_frame(v[0]) == "{\"t\":\"native\",\"id\":13}"); CHECK(v[1] == "{\"t\":\"casual\",\"reason\":\"te\\\"st\\u000a\"}"); }
        // a line that is far too long is passed over, and the next one is heard again
        s.say("{\"t\":\"peek\",\"x\":\"" + string((1 << 20) + 70000, 'a') + "\"}\n{\"t\":\"list\"}\n"); v = s.lines(1); CHECK(v.size() == 1 && v[0].find("list_ok") != string::npos); }
    // it breaks: nobody knows what was read, so all trophies are told again, the rest is not
    CHECK(until([] { return !connected() && !shows_messages(); })); trophy(20, false);
    { Server s(session(1)); CHECK(s.there()); auto v = s.lines(6); Sleep(60); s.read(); CHECK(v.size() == 6 && s.got.empty()); string ids; for (auto& l : v) if (l.find("\"native\"") != string::npos) ids += l.substr(l.find("\"id\":") + 5, 2) + (l.find("earlier") != string::npos ? "e " : " "); CHECK(v[0].find("hello") != string::npos && ids == "7,e 9,e 12 13 20 "); stop(); CHECK(!connected()); }
    CHECK(heard.find("connected with the launcher") != string::npos && heard.find("the launcher has gone") != string::npos);
    // a list of the port's own goes by names; what was told before the start is not lost
    _putenv(("RL_SESSION=" + session(3)).c_str()); save_loaded(); event("first_boss", true); { Server s(session(3)); CHECK(start(who()) && s.there()); event("first_boss", false); event("second", false); trophy(0, false); auto v = s.lines(5); Sleep(60); s.read(); CHECK(v.size() == 5 && s.got.empty()); if (v.size() == 5) { CHECK(without_frame(v[1]) == "{\"t\":\"save_loaded\"}" && v[2] == "{\"t\":\"event\",\"name\":\"first_boss\",\"earlier\":true}" && without_frame(v[3]) == "{\"t\":\"event\",\"name\":\"second\"}" && without_frame(v[4]) == "{\"t\":\"native\",\"id\":0}"); } stop(); }
    // a launcher that takes nothing never holds the game up
    _putenv(("RL_SESSION=" + session(2)).c_str()); { Server s(session(2), 64); CHECK(start(who()) && s.there() && until([] { return connected(); })); auto t = std::chrono::steady_clock::now(); for (uint32_t i = 0; i < 3000; i++) trophy(i, false); CHECK(std::chrono::steady_clock::now() - t < std::chrono::milliseconds(400)); Sleep(50); auto v = s.lines(3001, 8000); CHECK(v.size() == 3001); int right = 0; for (size_t i = 1; i < v.size(); i++) right += v[i].find("\"id\":" + std::to_string(i - 1) + ",") != string::npos; CHECK(right == 3000); trophy(5000, false); Sleep(20); auto u = std::chrono::steady_clock::now(); stop(); CHECK(std::chrono::steady_clock::now() - u < std::chrono::seconds(2)); }
    // only a pipe of this PC
    const string mine_ = session(77), long_ = session(78) + string(201 - session(78).size(), 'x'), before_ = "\\\\.\\pipe\\"; { Server open_(mine_), far_(long_); CHECK(open_.h != INVALID_HANDLE_VALUE && far_.h != INVALID_HANDLE_VALUE);
    for (const string& n : { string("\\\\elsewhere\\pipe\\x"), string("a/b"), string("\x01"), before_, before_ + "..\\pipe\\" + mine_, before_ + ".\\" + mine_, before_ + "x\\..\\" + mine_, before_ + "\\" + mine_, string("..\\pipe\\") + mine_, long_, before_ + ".. \\pipe\\" + mine_ }) { heard.clear(); _putenv(("RL_SESSION=" + n).c_str()); CHECK(start(who())); Sleep(30); CHECK(!connected()); stop(); CHECK(heard.find("not taken here") != string::npos && heard.find(session(7).substr(0, 14)) == string::npos); } }
    // and every ordinary name is one, with and without the beginning
    for (const string& n : { "{0F3A-99}." + mine_, "A name (with) #signs, " + mine_, "LOCAL\\" + mine_, "v1..2-" + mine_, mine_ + string(200 - mine_.size(), 'y') }) for (const string& b : { string(), before_ }) { Server s(n); if (s.h == INVALID_HANDLE_VALUE) { printf("Windows makes no such pipe: %s\n", n.c_str()); continue; } heard.clear(); _putenv(("RL_SESSION=" + b + n).c_str()); CHECK(start(who())); CHECK(s.there() && until([] { return connected(); })); stop(); }
    heard.clear(); _putenv(("RL_SESSION=" + session(79)).c_str()); CHECK(start(who())); Sleep(30); stop(); CHECK(heard.find("does not answer yet") != string::npos && heard.find(session(79)) == string::npos);      // nobody there: that is said too
    // the game's own list goes right behind each hello, before what is earned
    _putenv(("RL_SESSION=" + session(80)).c_str()); { auto w = who(); w.names = { { 1, "A \"b\" & c", "x\\y", 5 }, { 4, "D", "e", 10 }, { 5, "F", "g", 25 }, { 6, "H", "i", 50 } }; trophy(4, true); CHECK(start(w)); }
    for (int i = 0; i < 2; i++) { Server s(session(80)); CHECK(s.there()); auto v = s.lines(3); CHECK(v.size() == 3); if (v.size() == 3) { CHECK(v[0].find("\"hello\"") != string::npos); CHECK(v[2] == "{\"t\":\"native\",\"id\":4,\"earlier\":true}");
        CHECK(v[1] == "{\"t\":\"native_list\",\"achievements\":[{\"id\":1,\"title\":\"A \\\"b\\\" & c\",\"description\":\"x\\\\y\",\"gamerscore\":10},{\"id\":4,\"title\":\"D\",\"description\":\"e\",\"gamerscore\":20},{\"id\":5,\"title\":\"F\",\"description\":\"g\",\"gamerscore\":50},{\"id\":6,\"title\":\"H\",\"description\":\"i\",\"gamerscore\":100}]}"); } } stop();
    printf("%d of %d checks right\n", all - bad, all); return bad != 0;
}
