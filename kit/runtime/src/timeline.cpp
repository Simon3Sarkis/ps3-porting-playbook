// Tracy's own part, only in a build for the live timeline (timeline.h)
#ifdef TMX_TIMELINE
#include <TracyClient.cpp>
#include "rt.h"
namespace tmx::rt { const char* spu_name(); const char* timeline_name() { if (Thread* t = current()) return t->name[0] ? t->name : "without a name"; const char* s = spu_name(); return s ? s : "a thread of the port"; } }
#endif
