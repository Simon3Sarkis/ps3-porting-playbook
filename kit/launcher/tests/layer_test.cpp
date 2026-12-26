// Does the launcher speak the input layer's language? Every row of ours, with every value it offers and every key it can write, goes through the layer's own set(). Built with TMX_INPUT_LAYER=1 and the layer's sources.
#include "../src/options.h"
#include "input.h"
#include <cstdio>
#include <windows.h>
using namespace tmx; using namespace tmx::ui; static int checks, failed; static void check(bool ok, const std::string& what) { checks++; if (!ok) { failed++; printf("FAILED: %s\n", what.c_str()); } }
int main() {
    auto theirs = input::options(); auto name_of = [](const Option& o) { return o.part == "keys" ? "key." + o.name : o.part == "buttons" ? "pad." + o.name : o.name; }; int rows = 0; auto plain = [](std::string s) { std::string r; for (char c : s) if (c != ' ') r += (char)tolower(c); return r; };
    for (auto& o : options()) if (o.part == "controls" || o.part == "keys" || o.part == "buttons") { rows++; const input::Option* t = nullptr; for (auto& x : theirs) if (x.name == name_of(o)) t = &x; check(t, o.key + ": the layer does not know [" + o.part + "] " + o.name); if (!t) continue; check(plain(t->standard) == plain(o.otherwise), o.key + ": we say " + o.otherwise + ", the layer starts with " + t->standard); check(o.ready, o.key + " is not shown"); for (auto& v : o.values) check(input::set(t->name, v.value) && input::get(t->name) == v.value, o.key + ": cannot be " + v.value); if (o.is_key) check(input::set(t->name, "none") && input::set(t->name, ""), o.key + " can be cleared"); input::set(t->name, t->standard); }
    for (size_t i = 0, n = 0; i < theirs.size(); i++) if (theirs[i].name.starts_with("key.") && n++ >= input::INPUTS && !theirs[i].name.starts_with("key.menu_")) { bool have = false; for (auto& o : options()) have |= o.part == "keys" && name_of(o) == theirs[i].name; check(have, theirs[i].name + " has no row"); }   // everything the car can do is offered
    int keys = 0; for (int k = 1; k < 256; k++) if (auto s = key_from_vk(k); !s.empty() && k != VK_SHIFT && k != VK_CONTROL && k != VK_MENU) { keys++; check(input::key_code(s) == k, "key " + s + " is " + std::to_string(k) + " here and " + std::to_string(input::key_code(s)) + " there"); check(vk_from_key(s) == k, "key " + s + " does not come back"); }
    check(!input::set("pictures", "switch") && !input::set("nothing", "1") && input::key_code("NumPlus") == 0, "the layer refuses what it does not know"); check(rows > 30 && keys > 90, "rows and keys"); printf("%d rows, %d keys, %d checks, %d failed\n", rows, keys, checks, failed); return failed != 0;
}
