// haptics.h: the signal for the coils of a DualSense and the packets for a Switch controller, listened to by numbers. No controller is touched
#include "haptics.h"
#include "test.h"
#include <vector>
using namespace tmx::input;
constexpr float RATE = 48000;
struct Heard { double left = 0, right = 0, most = 0, hertz = 0, step = 0; };      // mean strengths, the highest value, how often the left one goes up through zero, the largest step between two samples
static Heard hear(Feeling& f, float seconds, Haptics how, float strength = 1) {
    Heard h; const int n = (int)(RATE * seconds); std::vector<float> v(2 * n); for (int i = 0; i < n; i += 480) f.write(v.data() + 2 * i, std::min(480, n - i), RATE, how, strength); int ups = 0;
    for (int i = 0; i < n; i++) { h.left += v[2 * i] * v[2 * i]; h.right += v[2 * i + 1] * v[2 * i + 1]; h.most = std::max({ h.most, (double)std::fabs(v[2 * i]), (double)std::fabs(v[2 * i + 1]) }); if (i) { ups += v[2 * i] >= 0 && v[2 * i - 2] < 0; h.step = std::max(h.step, (double)std::fabs(v[2 * i] - v[2 * i - 2])); } }
    h.left = std::sqrt(h.left / n); h.right = std::sqrt(h.right / n); h.hertz = ups / seconds; return h;
}
static void signal(Ppu&) {
    { Feeling f; CHECK(hear(f, .5f, Haptics::FULL).most == 0); f.happens({}); CHECK(hear(f, .5f, Haptics::FULL).most == 0); }                                             // nothing happens: nothing is felt
    { Feeling f; Happens h; h.engine = .5f; h.load = .5f; h.road = 1; h.boost = 1; f.happens(h); CHECK(hear(f, .5f, Haptics::VIBRATION).most == 0); CHECK(hear(f, .5f, Haptics::FULL).left > .03); }      // the game's own vibration only, or all
    double slow, quick; { Feeling f; Happens h; h.engine = .16f; f.happens(h); hear(f, .5f, Haptics::FULL); slow = hear(f, 1, Haptics::FULL).hertz; h.engine = 1; f.happens(h); hear(f, .5f, Haptics::FULL); quick = hear(f, 1, Haptics::FULL).hertz; printf("  engine: %.0f and %.0f hertz\n", slow, quick); CHECK(slow > 25 && slow < 90 && quick > slow * 1.5 && quick < 200); }
    { Feeling f; f.motors(0, 255); hear(f, .3f, Haptics::VIBRATION); const Heard h = hear(f, 1, Haptics::VIBRATION); CHECK(h.hertz > 60 && h.hertz < 75 && h.left > .35); f.motors(1, 0); hear(f, .5f, Haptics::VIBRATION); const Heard s = hear(f, 1, Haptics::VIBRATION); CHECK(s.hertz > 165 && s.hertz < 180); f.motors(0, 0); hear(f, .6f, Haptics::VIBRATION); CHECK(hear(f, .5f, Haptics::VIBRATION).most < .001); }
    { Feeling f; Happens h; f.happens(h); h.blows = 1; h.blow = 1; h.side = 1; f.happens(h); const Heard r = hear(f, .3f, Haptics::FULL); CHECK(r.right > .15 && r.left < r.right / 20); h.blows = 2; h.side = -1; f.happens(h); const Heard l = hear(f, .3f, Haptics::FULL); CHECK(l.left > .15 && l.right < l.left / 10); const double fades = hear(f, 2, Haptics::FULL).left; CHECK(fades < l.left / 3); CHECK(hear(f, .5f, Haptics::FULL).most == 0); }     // on the side it came from, and then it is over
    { Feeling f; Happens h; h.shots = 40; h.heavy = 7; h.blows = 9; h.blow = 1; f.happens(h); CHECK(hear(f, .2f, Haptics::FULL).most == 0); }                                // what was before the first look is not news
    { Feeling f; Happens h; f.happens(h); double most = 0, step = 0; for (int i = 0; i < 100; i++) { h = { 1, 1, 1, 1, (i % 3) - 1.f, 0, (uint32_t)i, (uint32_t)i, (uint32_t)i, 1 }; f.motors(1, i % 2 ? 255 : 0); f.happens(h); const Heard x = hear(f, .02f, Haptics::FULL); most = std::max(most, x.most); step = std::max(step, x.step); } printf("  all at once: at most %.3f, steps of %.3f\n", most, step); CHECK(most <= 1 && most > .7 && step < .35); }      // never too much for the coil, and no crack
    { Feeling f, g; f.motors(0, 200); g.motors(0, 200); const double a = hear(f, .5f, Haptics::VIBRATION).left, b = hear(g, .5f, Haptics::VIBRATION, .5f).left; CHECK(std::fabs(b / a - .5) < .02); Feeling n; n.motors(1, 255); CHECK(hear(n, .3f, Haptics::VIBRATION, 0).most == 0); }
}
static void tones(Ppu&) {
    Feeling::Tones t[2]{}; uint8_t p[HD_PACKET]; hd_packet(t, p); const uint8_t rest[10] = { 0x10, 0, 0, 1, 0x40, 0x40, 0, 1, 0x40, 0x40 }; CHECK(!memcmp(p, rest, sizeof p));      // what the controllers know as rest
    auto low = [&](float a, float hz) { t[0] = { a, hz, 0, 0 }; hd_packet(t, p); return (p[4] >> 7) | (p[5] - 0x40) << 1; }; auto high = [&](float a, float hz) { t[0] = { 0, 0, a, hz }; hd_packet(t, p); return p[3] >> 1; };
    static const struct { int step; float a; } known[] = { { 1, 514 / 65535.f }, { 8, 2192 / 65535.f }, { 15, 7372 / 65535.f }, { 16, 7698 / 65535.f }, { 24, 10887 / 65535.f }, { 31, 14744 / 65535.f }, { 32, 15067 / 65535.f }, { 50, 22251 / 65535.f }, { 100, 1 } };      // from the free table of these controllers
    for (auto& k : known) { const int l = low(k.a, 160), h = high(k.a, 320); if (std::abs(l - k.step) > 1 || std::abs(h - k.step) > 1) printf("  step %d: %d %d\n", k.step, l, h); CHECK(std::abs(l - k.step) <= 1 && std::abs(h - k.step) <= 1); }
    low(.5f, 160); CHECK((p[4] & 0x7F) == 0x40); low(.5f, 80); CHECK((p[4] & 0x7F) == 0x20); high(.5f, 320); CHECK(p[2] == 0 && (p[3] & 1)); high(.5f, 160); CHECK(p[2] == 0x80 && !(p[3] & 1));      // an octave is 32 steps
    int last = -1; for (float a = 0; a <= 1; a += .001f) { const int l = low(a, 100); CHECK(l >= last); last = l; }
    Feeling f; Happens h; f.happens(h); h.blows = 1; h.blow = 1; h.side = 1; f.happens(h); f.tones(t, .015f, Haptics::FULL, 1); CHECK(t[1].low > .9f && t[0].low < .01f); for (int i = 0; i < 200; i++) f.tones(t, .015f, Haptics::FULL, 1); CHECK(t[0].low == 0 && t[1].low < .001f); f.motors(0, 255); f.tones(t, .015f, Haptics::VIBRATION, .5f); CHECK(t[0].low > .25f && t[0].low < .35f);
}
static Test t1("hapticsignal", signal), t2("haptictones", tones);
