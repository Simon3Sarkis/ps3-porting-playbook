// The camera of the photo mode: where it stands, where it looks, how hands move it, and that it stays out of the ground. Only arithmetic; the casts come from outside (tests/photo). z is up, angles in radians, fov: the whole angle from the lower to the upper edge.
#pragma once
#if __has_include("camera.h")
#include "camera.h"                                                    // a game that keeps its camera out of walls has these already
#else
#include <algorithm>
#include <cmath>
namespace tmx::camera {
struct P { float x, y, z; }; struct Hit { float t; P at, normal; };     // z is up
inline P operator+(P a, P b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; } inline P operator-(P a, P b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; } inline P operator*(P a, float k) { return { a.x * k, a.y * k, a.z * k }; }
inline float dot(P a, P b) { return a.x * b.x + a.y * b.y + a.z * b.z; } inline P cross(P a, P b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; } inline P unit(P a) { float l = sqrtf(dot(a, a)); return l > 1e-6f ? a * (1 / l) : P{ 0, 0, 0 }; }
}
#endif
namespace tmx::rt::photo {
using camera::P; using camera::Hit;
constexpr double kPi = 3.14159265358979, kSteep = 1.55;                 // never quite straight up or down: there left and right have no meaning
struct Eye { double x = 0, y = 0, z = 0, yaw = 0, pitch = 0, roll = 0, fov = 0.9; bool operator==(const Eye&) const = default; };
struct Axes { P right, ahead, up; };
inline Axes axes(const Eye& e) {
    const double cp = cos(e.pitch), sp = sin(e.pitch), cy = cos(e.yaw), sy = sin(e.yaw), cr = cos(e.roll), sr = sin(e.roll); const P f{ (float)(cp * cy), (float)(cp * sy), (float)sp }, r{ (float)sy, (float)-cy, 0 }, u = camera::cross(r, f); return { r * (float)cr + u * (float)-sr, f, u * (float)cr + r * (float)sr };       // roll: the picture's upper edge leans to the right
}
inline Eye eye_of(P at, P ahead, P up, double fov) {                    // from what the game's camera has
    ahead = camera::unit(ahead); Eye e; e.x = at.x; e.y = at.y; e.z = at.z; e.fov = fov; e.pitch = std::clamp(asin(std::clamp((double)ahead.z, -1., 1.)), -kSteep, kSteep); e.yaw = atan2(ahead.y, ahead.x); const Axes a = axes(e); e.roll = atan2(camera::dot(up, a.right), camera::dot(up, a.up)); if (fabs(e.roll) < 0.002) e.roll = 0; return e;
}
struct Hands { double ahead = 0, right = 0, up = 0, turn = 0, tilt = 0, roll = 0, zoom = 0; };      // -1 .. 1, a second long: how far along; turn, tilt: radians a second at the full push
struct Box { P low, high; };
constexpr float kAway = 1.2f;                                          // so far away from walls and ground
// From one place to the next without going through anything: along walls, over ground. ray(from, to, hit): the first piece on the way that turns its front to where the ray comes from
template <class Ray> P slide(P from, P to, Ray&& ray) {
    const P start = from; for (int i = 0; i < 4; i++) {
        P d = to - from; const float far_ = sqrtf(camera::dot(d, d)); if (far_ < 1e-5f) return from; Hit h; const P beyond = to + d * (kAway / far_); if (!ray(from, beyond, h)) { from = to; break; }
        const float deep = camera::dot(to - h.at, h.normal) - kAway; if (deep >= 0) { from = to; break; } to = to - h.normal * deep; if (i == 3) return start;
    }
    // along a wall at a small angle it would still come nearer bit by bit: feelers to six sides push it away again, where there is room
    for (int i = 0; i < 6; i++) { const float k = (i & 1 ? 1.6f : -1.6f) * kAway; const P side{ i < 2 ? k : 0, i / 2 == 1 ? k : 0, i > 3 ? k : 0 }; Hit h, no; if (!ray(from, from + side, h)) continue; const float room = camera::dot(from - h.at, h.normal); if (room >= kAway) continue; const P away = from + h.normal * (kAway - room); if (!ray(from, away + h.normal * 0.1f, no)) from = away; }
    return from;
}
template <class Ray> void move(Eye& e, const Hands& h, double seconds, double speed, const Box& box, bool through, Ray&& ray) {       // speed: units a second at the full push
    seconds = std::clamp(seconds, 0., 0.1); const double slower = std::clamp(tan(e.fov / 2) / 0.5, 0.05, 1.5);       // zoomed in, the same push turns less, or nothing far away could be aimed at
    e.yaw = remainder(e.yaw - h.turn * seconds * slower, 2 * kPi); e.pitch = std::clamp(e.pitch + h.tilt * seconds * slower, -kSteep, kSteep); e.roll = std::clamp(e.roll + h.roll * seconds * 0.8, -kPi, kPi); e.fov = std::clamp(e.fov * exp(-h.zoom * seconds * 1.1), 0.07, 2.2);
    if (!h.ahead && !h.right && !h.up) return; const Axes a = axes({ 0, 0, 0, e.yaw, e.pitch, 0, 1 }); const double s = speed * seconds; const P from{ (float)e.x, (float)e.y, (float)e.z };
    P to = from + a.ahead * (float)(h.ahead * s) + a.right * (float)(h.right * s); to.z += (float)(h.up * s); to = { std::clamp(to.x, box.low.x, box.high.x), std::clamp(to.y, box.low.y, box.high.y), std::clamp(to.z, box.low.z, box.high.z) }; if (!through) to = slide(from, to, ray); e.x = to.x; e.y = to.y; e.z = to.z;
}
// How unsharp things are: the widest circle, in lines of a picture of 1080, for a lens set to `focus`, by strength 0 .. 1. A real lens is nearly sharp everywhere when it looks far away; so that the row does something there too, the effect falls more slowly than on a real one
inline double circle_of(double strength, double focus, double fov) { return strength * 34 * pow(30 / std::clamp(focus, 3., 3000.), 0.45) * pow(0.5 / std::max(tan(fov / 2), 0.03), 0.5); }
// A picture is put together from many looks. One that never comes (the card had no room for it, the effects were not its own) must not hold the player: it is asked for again, and after a while the picture is given up
struct Patience {
    enum What { WAIT, AGAIN, GIVE_UP }; static constexpr double kSeconds = 4; static constexpr unsigned kPictures = 12, kLost = 6; double since = 0; unsigned pictures = 0, lost = 0;      // kLost: more pictures than are ever under way
    void came(double now) { since = now; pictures = lost = 0; }
    What missed(double now) { pictures++; if (now - since > kSeconds && pictures >= kPictures) return GIVE_UP; if (++lost < kLost) return WAIT; lost = 0; return AGAIN; }
};
// The picture in many small steps of a pixel: `times` larger, and `smooth` looks across and down for each of its pixels. All looks for one finished part follow each other, so only one part has to be kept at the full depth
struct Looks {
    unsigned times = 1, smooth = 4; unsigned all() const { return times * times * smooth * smooth; }
    struct One { unsigned px, py; bool first, last; float x, y; };      // px, py: which of the times x times pixels it is for; x, y: how far the scene is to be shifted, right and down, in pixels of the picture that is drawn
    One at(unsigned i) const { const unsigned n = smooth * smooth, p = i / n, s = i % n, px = p % times, py = p / times; const float k = (float)(times * smooth); auto to = [&](unsigned q, unsigned a) { const float v = 0.5f - ((float)(q * smooth + a) + 0.5f) / k; return v == 0 ? 1e-6f : v; }; return { px, py, s == 0, s == n - 1, to(px, s % smooth), to(py, s / smooth) }; }
};
}
