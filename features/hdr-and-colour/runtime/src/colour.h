// The colours of the 3D scene, for SDR and HDR alike: what the player sets (page COLOUR), what somebody else puts in its place for a while (the photo mode), and the numbers that shaders/colour.glsl works with.
// Knows no game. All of it in one header, so that whoever draws needs no further file. The scene only: menus and signs are drawn later and are never touched.
// Everything at 0 is the original: neutral() is true then, and the renderer uses the shader that knows nothing of this.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
namespace tmx::rt {
struct Colour {                                                       // exposure in stops, -3 .. 3; all others -1 .. 1. 0: the original
    float exposure = 0, contrast = 0, highlights = 0, shadows = 0, saturation = 0, temperature = 0, gamma = 0, black = 0;
    bool operator==(const Colour&) const = default; bool neutral() const { return *this == Colour{}; }
};
namespace colour {
struct Part { const char* name; float Colour::* at; float most; };    // the names of the settings, in the order of the page
inline constexpr Part kParts[] = { { "exposure", &Colour::exposure, 3 }, { "contrast", &Colour::contrast, 1 }, { "highlights", &Colour::highlights, 1 }, { "shadows", &Colour::shadows, 1 }, { "saturation", &Colour::saturation, 1 }, { "temperature", &Colour::temperature, 1 }, { "gamma", &Colour::gamma, 1 }, { "black", &Colour::black, 1 } };
struct Store { std::mutex lock; Colour own, other; bool taken = false; float photo[8]{}; }; inline Store store;
}
inline void colour_override(const Colour* c) { std::lock_guard l(colour::store.lock); colour::store.taken = c != nullptr; if (c) colour::store.other = *c; }      // any thread, from the next picture on; nullptr: the player's own again
inline Colour colour_now() { std::lock_guard l(colour::store.lock); return colour::store.own; }                                              // the player's own
inline void photo_look_set(const float (&v)[8]) { std::lock_guard l(colour::store.lock); memcpy(colour::store.photo, v, sizeof v); }          // for shaders/photo_look.glsl; all 0: it is not called
namespace colour {
// "exposure" = "0.5", "contrast" = "-20" (all but exposure in per cent). false: there is no such colour or value
inline bool set(const std::string& name, const std::string& value) {
    for (const Part& p : kParts) if (name == p.name) { char* end = nullptr; float v = std::strtof(value.c_str(), &end); if (end == value.c_str() || *end || !std::isfinite(v)) return false; if (p.at != &Colour::exposure) v /= 100; if (std::abs(v) > p.most) return false; std::lock_guard l(store.lock); store.own.*p.at = v; return true; }
    return false;
}
inline void from_environment() { for (const Part& p : kParts) { std::string v = "TMX_COLOUR_"; for (const char* c = p.name; *c; c++) v += (char)(*c - 32); if (const char* e = std::getenv(v.c_str()); e && *e) set(p.name, e); } }
// The curve of shaders/colour.glsl for one brightness, as it stands there: what white becomes decides how much the shoulder of an SDR picture has to hold back
struct Numbers { float v[4][4]; bool any, photo; };                   // look[0] .. look[3] of the uniform block
inline float step_(float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.f, 1.f); return x * x * (3 - 2 * x); }
constexpr float kPivot = 0.46f;                                       // middle grey, as it is sent to the display
inline float curve(const Numbers& n, float p) {
    const float g = n.v[1][0], c = n.v[1][1]; auto below = [&](float x) { return kPivot * std::pow(std::pow(x, g) / kPivot, c); }; float q = p <= 1 ? below(p) : below(1) * (1 + g * c * (p - 1));
    return q * (1 + n.v[1][2] * step_(0.35f, 1, q)) * (1 + n.v[1][3] * (1 - step_(0, 0.55f, q)));
}
inline Numbers numbers() {
    Colour c; Numbers n{}; { std::lock_guard l(store.lock); c = store.taken ? store.other : store.own; memcpy(n.v[2], store.photo, sizeof store.photo); } for (float x : { n.v[2][0], n.v[2][1], n.v[2][2], n.v[2][3], n.v[3][0], n.v[3][1], n.v[3][2], n.v[3][3] }) n.photo |= x != 0; n.any = !c.neutral() || n.photo;
    const float t = std::clamp(c.temperature, -1.f, 1.f); float r = std::exp2(0.32f * t), g = std::exp2(-0.02f * std::abs(t)), b = std::exp2(-0.55f * t); const float y = 0.2126f * r + 0.7152f * g + 0.0722f * b, e = std::exp2(std::clamp(c.exposure, -3.f, 3.f)) / y;      // warm or cold, grey stays as bright as it was
    n.v[0][0] = r * e; n.v[0][1] = g * e; n.v[0][2] = b * e; n.v[0][3] = 1 + std::clamp(c.saturation, -1.f, 1.f);
    n.v[1][0] = std::exp2(-0.6f * std::clamp(c.gamma, -1.f, 1.f)); n.v[1][1] = std::exp2(0.6f * std::clamp(c.contrast, -1.f, 1.f)); n.v[1][2] = 0.25f * std::clamp(c.highlights, -1.f, 1.f); n.v[1][3] = 0.6f * std::clamp(c.shadows, -1.f, 1.f); return n;
}
inline float black() { std::lock_guard l(store.lock); return std::clamp((store.taken ? store.other : store.own).black, -1.f, 1.f); }
inline float white_of(const Numbers& n) { return curve(n, 1); }       // where white goes: above 1 the shoulder of an SDR picture brings it back to 1
}
}
