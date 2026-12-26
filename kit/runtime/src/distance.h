// How far the game may draw, given the room in its lists. Only arithmetic; the numbers come from the game's memory (distance.cpp) or from tests/distance.
//   What is in a picture only because of the option is an extra. Extras never get the whole list: room for the original things stays free, so no wall, street or ground is missing (left). How many those will be the last picture tells, as long as
//   the camera goes on from where it was; after a jump of the camera it is more than were ever seen.
//   All of a picture is drawn with the same distance k. The game's own tables tell how many things would come in at any other distance: k stays where it is as long as they fit, and goes farther only slowly and when there is clearly room.
#pragma once
#include <algorithm>
#include <cmath>
namespace tmx::distance {
constexpr float kMost = 3, kStart = 1.5f;                               // the farthest that can be asked for. The first picture that knows how full the lists would be goes so far at most
constexpr int kList = 4096, kOriginals = 3100, kPicture = 16384, kOriginalsAll = 10000;         // things in a list; kept free for the original ones after a jump (2948 seen, with eight opponents); the same for all lists of a picture together
constexpr int kSteps = 64, kLists = 32;                                 // distances that are told apart, from 1 to kMost; lists in one picture
struct Reach {
    struct List { unsigned id; int extras, drawn, plain, kept; int want[kSteps]; } lists[kLists]; int used = 0, all = 0; List* at = nullptr;         // extras: things, drawn: objects they belong to; plain: original things; kept: room for those; want: objects that come in when the distance goes this step farther; all: extras in the picture so far
    float k = 1, weight = 4, originals = 0, together = 0, step = 0.1f; double now = -1, calm = 0, begun = -1; bool cut = false, known = false, rising = false; int none = 0, before[kLists]{}, many = 0;          // weight: things in an object, goes back to 4 while nothing is there to tell; originals, together: the most in a list, in a picture; step: how long a picture takes; cut: something had no room any more; none: so many pictures get no extras; before: original things in the last picture's lists
    static float far_of(int step) { return powf(kMost, (step + 1.f) / kSteps); }
    static int step_of(float square) { return square >= kMost * kMost ? kSteps : std::max((int)(logf(square) / logf(kMost) * kSteps / 2), 0); }       // square: of the k at which it comes in
    int kept(int list, bool jump) const { int most = std::max(kOriginals, (int)originals + 100); return none ? kList : jump || list >= many ? most : before[list] + 120 + (int)(4500 * step); }       // most that ever came in while driving, from one picture to the next at 30 a second: 219
    int next() const { return std::min(used, kLists - 1); }           // the number of the list that comes next, if it is a new one
    void open(unsigned id, bool jump) { for (int i = 0; i < used; i++) if (lists[i].id == id) { at = &lists[i]; return; } int i = next(); used = i + 1; at = &lists[i]; *at = List{}; at->id = id; at->kept = kept(i, jump); }           // jump: the camera of this list is somewhere else than in the last picture
    void close(int things) { if (!at) return; at->plain = things - at->extras; originals = std::max(originals, (float)at->plain); if (things >= kList && at->extras) none = 2; }            // the list that was open has so many things now. Full: the next picture shows how many the original has
    int room_for_all() const { return kPicture - std::max(kOriginalsAll, (int)(together * 1.1f)); }
    int left(int room, float memory) const { return memory > 0.8f ? 0 : std::max(0, std::min(std::min(room, kList) - at->kept - at->extras, room_for_all() - all)); }                    // so many extras still fit into the open list; room: how many things the game lets in at all
    void want(float square) { if (int s = step_of(square); s < kSteps) at->want[s]++; }
    void extra(int things) { at->extras += things; all += things; at->drawn++; }
    float fit(float asked, float full = 0.8f) const {                                    // how far the last picture's lists would have had room, filled to this share
        float best = asked, sum[kSteps]{}; for (int l = 0; l <= used; l++) { float n = 0, room = (float)(l < used ? kList - kept(l, false) : room_for_all()), w = l == used ? 1 : lists[l].drawn < 20 ? weight : (float)lists[l].extras / lists[l].drawn; for (int s = 0; s < kSteps; s++) { if (l < used) sum[s] += lists[l].want[s] * w, n += lists[l].want[s] * w; else n += sum[s]; if (n > full * room) best = std::min(best, far_of(s - 1)); } } return std::max(best, 1.f);
    }
    void picture(double time, float asked) {                          // a new picture begins, its lists are closed
        float t = now < 0 ? 0 : (float)(time - now); if (now < 0 || t > 1) known = false; step = t = std::clamp(t, 0.f, 0.1f); now = time; int objects = 0, drawn = 0, plain = 0; for (int l = 0; l < used; l++) { drawn += lists[l].drawn; plain += before[l] = lists[l].plain; for (int n : lists[l].want) objects += n; } many = known ? used : 0;
        if (drawn >= 20) weight = std::max((float)all / drawn, 1.f); else weight += (4 - weight) * t; originals *= 1 - t / 20; together = std::max(together * (1 - t / 20), (float)plain); if (all && plain + all >= kPicture) none = 2; if (none) none--; float best = fit(asked); k = std::min(k, asked);
        if (!known) { k = objects ? std::min(best, kStart) : 1; known = objects > 0; begun = calm = time; rising = false; }                  // nothing is known at first: the original distance
        else if (cut) { k = std::min(k, best); calm = time; rising = false; }
        else { bool soon = time - begun < 5; if (float most = fit(asked, 0.92f); k > most) { k = std::max(most, k * (1 - 0.5f * t)); calm = time; } if (best < std::min(k * 1.15f, asked)) calm = time; if (time - calm > 1 || soon) rising = best > k; if (rising) k = std::min(k * (1 + t * (soon ? 1.f : 0.1f)), best); }
        used = all = 0; at = nullptr; cut = false;
    }
};
}
