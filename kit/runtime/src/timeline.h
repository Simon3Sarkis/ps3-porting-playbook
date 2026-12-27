// The live timeline (Tracy, BSD licence; tools/timeline.py builds and starts it): every wait of every thread of the console with its name, and the pictures. In a normal build nothing of it exists
#pragma once
#ifdef TMX_TIMELINE
#include <tracy/TracyC.h>
#include <cstring>
namespace tmx::rt {
const char* timeline_name();                                            // the console's name of the thread that asks
struct Doing {                                                         // always set by the thread itself: text = the wait begins, nullptr = it is over
    const char* volatile what = nullptr; TracyCZoneCtx zone{}; bool open = false; operator const char*() const { return what; }
    void operator=(const char* s) { if (open) { TracyCZoneEnd(zone); open = false; } what = s; if (s) { zone = ___tracy_emit_zone_begin_alloc(___tracy_alloc_srcloc_name(0, timeline_name(), strlen(timeline_name()), s, strlen(s), s, strlen(s), 0), 1); open = true; } }
};
inline void timeline_picture() { TracyCFrameMark; }
}
#else
namespace tmx::rt { using Doing = const char* volatile; inline void timeline_picture() {} }
#endif
