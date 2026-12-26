// Night mode by numbers, without a device: levels that last, a bang out of silence, pumping, the ceiling, 2, 6 and 8 speakers, and off = not a bit changed.
#include "../../runtime/src/night_mode.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
using namespace tmx::rt; static int bad; 
#define CHECK(x) do { if (!(x)) { bad++; printf("  WRONG line %d: %s\n", __LINE__, #x); } } while (0)
static const double PI = 3.14159265358979; static float db(double x) { return (float)(20 * std::log10(x + 1e-12)); } static double level(float d) { return std::pow(10.0, d / 20); }
struct Sound { unsigned n; std::vector<float> x; explicit Sound(unsigned c) : n(c) {} size_t size() const { return x.size() / n; }
    void tone(double seconds, float rms, double hz = 440) { double a = level(rms) * std::sqrt(2.0); size_t from = size(); for (size_t i = 0; i < (size_t)(seconds * 48000); i++) for (unsigned c = 0; c < n; c++) x.push_back((float)(c < 2 ? a * std::sin(2 * PI * hz * (double)(from + i) / 48000) : 0)); }
    float rms(double a, double b) const { double s = 0; size_t k = 0; for (size_t i = (size_t)(a * 48000); i < (size_t)(b * 48000) && i < size(); i++, k++) for (unsigned c = 0; c < 2; c++) s += (double)x[i * n + c] * x[i * n + c]; return db(std::sqrt(s / (2 * (double)k))); }
    float peak(double a = 0, double b = 1e9) const { float p = 0; for (size_t i = (size_t)(a * 48000); i < size() && (double)i < b * 48000; i++) for (unsigned c = 0; c < n; c++) p = std::max(p, std::fabs(x[i * n + c])); return p; }
    void night(NightMode& m, bool on, unsigned piece = 480) { for (size_t i = 0; i < size(); i += piece) m.process(&x[i * n], (unsigned)std::min<size_t>(piece, size() - i), n, on); } };
int main() {
    // the curve: never falls, and brings 37 dB down to less than half
    for (float l = -80; l < 0; l += 0.5f) CHECK(l + 0.5f + NightMode::curve(l + 0.5f) > l + NightMode::curve(l)); CHECK(std::fabs(NightMode::curve(-30)) < 2.5f); CHECK(NightMode::curve(-47) > 9.5f); CHECK(NightMode::curve(-21) < -3.5f && NightMode::curve(-8) < -12);
    for (unsigned n : { 2u, 6u, 8u }) {
        NightMode m; Sound s(n); s.tone(3, -45); s.tone(3, -20); s.tone(3, -8); s.tone(4, -45); Sound in = s; s.night(m, true); float quiet = s.rms(2, 3), middle = s.rms(5, 6), loud = s.rms(8, 9), after = s.rms(12, 13); printf("%u speakers: -45 -> %.1f, -20 -> %.1f, -8 -> %.1f, again -45 -> %.1f dB, peak %.3f\n", n, quiet, middle, loud, after, s.peak());
        CHECK(std::fabs(quiet + 35.5f) < 1); CHECK(std::fabs(middle + 26) < 1.5f); CHECK(loud < -20 && loud > -23.5f); CHECK(std::fabs(after - quiet) < 0.5f); CHECK(s.peak() <= NightMode::CEILING); CHECK(s.rms(0.5, 1) > in.rms(0.5, 1) + 4); }
    { // a bang out of near silence: the first 20 ms are not louder than what lasts by more than 6 dB
        NightMode m; Sound s(2); s.tone(3, -50, 200); s.tone(1, -6, 100); float jump = 0, was = 0; for (size_t i = 0; i < s.size(); i++) { m.process(&s.x[i * 2], 1, 2, true); if (i > 9600) jump = std::max(jump, std::fabs(m.gain() - was)); was = m.gain(); } CHECK(jump < 0.02f); float first = s.peak(3, 3.03), lasts = s.peak(3.5, 4); printf("bang: first %.3f, lasting %.3f\n", first, lasts); CHECK(first < lasts * 2); CHECK(first <= NightMode::CEILING); }
    { // no pumping: 10 dB up and down four times a second, as shots over an engine: the gain moves by less than 3 dB
        NightMode m; Sound s(2); for (int i = 0; i < 24; i++) s.tone(0.125, i & 1 ? -14.f : -24.f, 300); float low = 99, high = -99; for (size_t i = 0; i < s.size(); i += 48) { m.process(&s.x[i * 2], 48, 2, true); if (i > 48000) low = std::min(low, db(m.gain())), high = std::max(high, db(m.gain())); } printf("pumping: gain between %.1f and %.1f dB\n", low, high); CHECK(high - low < 3); }
    { // after a loud second the gain comes back slowly: not at all for 0.1 s, then by 14 dB a second
        NightMode m; Sound s(2); s.tone(1, -8); s.tone(2, -45); s.night(m, true, 48); NightMode k; Sound t(2); t.tone(1, -8); t.tone(2, -45); float g[4]; int j = 0; for (size_t i = 0; i < t.size(); i += 48) { k.process(&t.x[i * 2], 48, 2, true); for (double at : { 1.0, 1.1, 1.6, 2.6 }) if (i == (size_t)(at * 48000)) g[j++] = db(k.gain()); } printf("after a loud second: %.1f, %.1f, %.1f, %.1f dB\n", g[0], g[1], g[2], g[3]); CHECK(std::fabs(g[1] - g[0]) < 0.2f); CHECK(g[2] - g[1] > 4 && g[2] - g[1] < 7.5f); CHECK(g[3] > 5); }
    { // switching on makes no hole (a tone whose waves meet again after the delay)
        NightMode m; Sound s(2); s.tone(1, -34, 48000.0 / (NightMode::AHEAD - 1)); for (size_t i = 0; i < s.size(); i += 480) m.process(&s.x[i * 2], 480, 2, i >= 24000); float low = 99; for (double a = 0.49; a < 0.55; a += 0.002) low = std::min(low, s.rms(a, a + 0.008)); printf("switched on: never below %.1f dB\n", low); CHECK(low > -34.5f); }
    { // a lasting tone gets no ripple from the gain
        NightMode m; Sound s(2); s.tone(4, -14, 50); float low = 99, high = -99; for (size_t i = 0; i < s.size(); i += 16) { m.process(&s.x[i * 2], 16, 2, true); if (i > 96000) low = std::min(low, db(m.gain())), high = std::max(high, db(m.gain())); } printf("50 Hz: gain ripples by %.2f dB\n", high - low); CHECK(high - low < 0.5f); }
    { // noise far over full scale and broken numbers: the ceiling holds, everything stays a number
        NightMode m; Sound s(8); std::mt19937 r(5); std::normal_distribution<float> d(0, 1.5f); for (int i = 0; i < 48000 * 8; i++) s.x.push_back(i % 9001 ? d(r) : i % 2 ? INFINITY : NAN); s.night(m, true, 333); CHECK(s.peak(0.05) <= NightMode::CEILING * 1.0001f); for (float f : s.x) if (!std::isfinite(f)) { CHECK(!"a number"); break; } }
    { // single clicks at full scale in a quiet moment: far too short for the level, the ceiling holds them
        NightMode m; Sound s(2); s.tone(3, -50); for (size_t i = 48000; i < s.x.size(); i += 9973) s.x[i] = i & 1 ? 1.f : -1.f; s.night(m, true, 100); CHECK(s.peak() <= NightMode::CEILING); CHECK(s.peak() > 0.3f); }
    { // off: not a bit, also after it was on; the switch itself makes no jump
        NightMode m; Sound s(6); s.tone(1, -20, 300); for (size_t i = 100; i < s.x.size(); i += 97) s.x[i] = -0.0f; s.x[6 * 40000] = NAN; Sound in = s; s.night(m, false); CHECK(!memcmp(s.x.data(), in.x.data(), s.x.size() * 4)); s.night(m, true); s = in; s.night(m, false); size_t last = 0; for (size_t i = 0; i < s.x.size(); i++) if (memcmp(&s.x[i], &in.x[i], 4)) last = i / 6; printf("off again after %zu samples\n", last); CHECK(last > 400 && last < 1000); Sound t = in; t.night(m, false); CHECK(!memcmp(t.x.data(), in.x.data(), t.x.size() * 4)); }
    { NightMode m; Sound s(2); s.tone(1, -20, 200); float step = 0, own = 0; for (size_t i = 1; i < s.size(); i++) own = std::max(own, std::fabs(s.x[i * 2] - s.x[i * 2 - 2])); for (size_t i = 0; i < s.size(); i += 480) m.process(&s.x[i * 2], 480, 2, i > 12000 && i < 36000); for (size_t i = 1; i < s.size(); i++) step = std::max(step, std::fabs(s.x[i * 2] - s.x[i * 2 - 2])); printf("largest step %.4f, of the tone %.4f\n", step, own); CHECK(step < own * 1.3f); }
    printf(bad ? "night mode: %d WRONG\n" : "night mode: all right\n", bad); return bad != 0;
}
