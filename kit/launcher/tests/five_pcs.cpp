// five_pcs.exe     what the first start chooses on five kinds of PC (player standard 5.1), with this game's own rows and made-up cards. A table, and what must never be: a picture larger than the display, a size that needs more memory than the card has, a row whose choice is not on its list, an effect of the graphics card where there is none
#include "pc_settings.h"
#include "options.h"
#include <cstdio>
#include <string>
using namespace tmx; static int checks, failed; static void check(bool ok, const char* pc, const std::string& what) { checks++; if (!ok) { failed++; printf("WRONG %s: %s\n", pc, what.c_str()); } }
int main() {
    struct { const char* name; pc::Pc pc; int most; } all[] = { { "strong card, 4K", { 3840, 2160, 24000, "NVIDIA GeForce RTX 4090" }, 2160 }, { "laptop, 8 GB, 1080p", { 1920, 1080, 3900, "NVIDIA GeForce GTX 1650" }, 1080 }, { "built-in Intel", { 1920, 1080, 128, "Intel(R) UHD Graphics 630" }, 720 }, { "built-in AMD", { 2560, 1600, 512, "AMD Radeon 780M Graphics" }, 1080 }, { "Steam Deck", { 1280, 800, 1024, "AMD Custom GPU 0405" }, 800 } };
    printf("%-20s", ""); for (auto& p : all) printf(" | %-19s", p.name); printf("\n");
    for (auto& o : ui::options()) {
        if (!o.ready || o.is_key) continue; std::string v[5]; bool other = false; for (int i = 0; i < 5; i++) { v[i] = pc::suits(o, all[i].pc); other |= v[i] != o.otherwise;
            bool there = o.values.empty() || v[i] == o.otherwise; for (auto& x : o.values) there |= x.value == v[i] && x.unavailable.empty(); check(there, all[i].name, o.key + " = " + v[i] + " is not on its list");
            if (int w = 0, h = 0; o.key == "resolution" && (v[i] == "display" ? (h = all[i].pc.height) > 0 : sscanf(v[i].c_str(), "%dx%d", &w, &h) == 2)) check(h <= all[i].most, all[i].name, "resolution " + v[i]);
            if (all[i].pc.built_in()) { check(o.key != "upscaling" || v[i] == "off" || v[i].starts_with("fsr") || v[i].starts_with("xess"), all[i].name, "upscaling " + v[i]); check(o.key != "frame_rate" || v[i] != "unlimited", all[i].name, "no limit for the picture rate"); } }
        if (other) { printf("%-20s", o.key.c_str()); for (auto& x : v) printf(" | %-19s", x.c_str()); printf("   (else %s)\n", o.otherwise.c_str()); }
    }
    printf("%d checks, %d failed\n", checks, failed); return failed != 0 || !checks;
}
