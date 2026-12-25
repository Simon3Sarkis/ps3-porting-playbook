// Where a camera has to stand so that it is neither behind a wall nor below the ground, nor so near that the front edge of its view cuts them open. Only arithmetic; the casts come from outside (camera.cpp, tests/camera).
#pragma once
#include <algorithm>
#include <cmath>
namespace tmx::camera {
struct P { float x, y, z; }; struct Hit { float t; P at, normal; }; struct View { float front, half, shape; };   // z is up. A view: where it begins, the tangent of half its vertical angle, height / width
inline P operator+(P a, P b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; } inline P operator-(P a, P b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; } inline P operator*(P a, float k) { return { a.x * k, a.y * k, a.z * k }; }
inline float dot(P a, P b) { return a.x * b.x + a.y * b.y + a.z * b.z; } inline P cross(P a, P b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; } inline P unit(P a) { float l = sqrtf(dot(a, a)); return l > 1e-6f ? a * (1 / l) : P{ 0, 0, 0 }; }
constexpr float kGround = 0.35f, kFree = 0.5f, kMost = 60, kFall = 25;   // steeper than about 70 degrees is a wall, not ground; room between ground and view; the highest lift; how fast a lift ends (a second). A car is about 15 long
constexpr float kNear = 9, kBack = 60, kDeep = 300;                                 // a wall brings the camera no nearer than this to the middle of the car, or it would be inside it; how fast it goes back to its place (a second); how far below ground is looked for
// How far the front edge of the view reaches towards a surface with this direction: the lowest of its four corners
inline float reach(P eye, P look, View v, P normal) {
    P f = unit(look - eye), r = unit(cross(f, { 0, 0, 1 })), u = cross(r, f); float low = 0;
    for (int i = 0; i < 4; i++) low = std::min(low, dot((f + u * (i & 1 ? v.half : -v.half) + r * ((i & 2 ? v.half : -v.half) / v.shape)) * v.front, normal)); return -low;
}
// ray(from, to, hit): the first piece of the level on the way, and only pieces that turn their front to where the ray comes from. So a wall between the car and the camera is one that the camera sees from behind. The game draws
//   houses and pillars there half see-through, and with ground below the camera all is well: nothing changes. Without any ground below it the camera is inside a rock or a slope, where nothing was built. The result: how much shorter the way from the look to the camera has to be
template <class Ray> float closer(P eye, P look, View v, Ray&& ray) {
    if (!(v.front > 0 && v.front < 10 && v.half > 0 && v.shape > 0) || !(dot(eye, eye) < 1e12f && dot(look, look) < 1e12f)) return 0; Hit h; P d = eye - look; float far_ = sqrtf(dot(d, d)); if (far_ <= kNear || !ray(look, eye, h) || h.normal.z > kGround) return 0;
    if (Hit g; ray(eye, { eye.x, eye.y, eye.z - kDeep }, g)) return 0;
    float away = -dot(d, h.normal) / far_; return std::clamp(far_ * (1 - h.t) + (reach(eye, look, v, h.normal) + kFree) / std::max(away, 0.05f), 0.f, far_);
}
// The first piece on the way, again: one cast tells whether the ground lies between the camera and what it looks at, the other finds the ground at the camera
template <class Ray> float lift(P eye, P look, View v, Ray&& ray) {
    if (!(v.front > 0 && v.front < 10 && v.half > 0 && v.shape > 0) || !(dot(eye, eye) < 1e12f && dot(look, look) < 1e12f)) return 0; Hit h, g; float top = eye.z; bool below = false;
    if (ray(look, eye, h) && h.normal.z > kGround) { below = true; P d = eye - h.at; float far_ = sqrtf(d.x * d.x + d.y * d.y); top = std::max(eye.z, h.at.z + std::min(2.7f * far_, 0.7f * far_ + 4) + 1); }   // not higher than a slope can be, or a bridge above would count
    if (!ray({ eye.x, eye.y, top }, { eye.x, eye.y, eye.z - 4 * v.front }, g) || g.normal.z <= kGround) { if (!below) return 0; g = { 0, { eye.x, eye.y, h.at.z }, { 0, 0, 1 } }; }   // the ground ends before the camera or becomes a wall: as if it went on level. Its slope says nothing about places far away
    float up = 0; for (int i = 0; i < 3; i++) { P e = eye; e.z += up; up = std::max(0.f, up + (reach(e, look, v, g.normal) + kFree - dot(e - g.at, g.normal)) / g.normal.z); }   // raising it turns the view a little, so again
    return std::min(up, kMost);
}
// A lift comes at once, or the hole would show, and ends slowly, or the picture would jump at the edges of the ground's pieces
struct Keep {
    unsigned who = 0; P eye{}; double at = -1; float up = 0, in = 0;
    // nearer(..) first, then next(..) for the same picture. e: where the game puts the camera
    float nearer(P e, float need, double now) { return in = same(e, now) ? std::max(need, in - kBack * (float)(now - at)) : need; }
    float next(P e, float need, double now) { up = same(e, now) ? std::max(need, up - kFall * (float)(now - at)) : need; eye = e; at = now; return up; }
    bool same(P e, double now) const { P d = e - eye; return at >= 0 && now >= at && now - at < 0.25 && dot(d, d) < 400; }
};
}
