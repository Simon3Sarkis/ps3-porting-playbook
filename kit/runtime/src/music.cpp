// cellMusicUtility: music from the console's own collection. There is none here: the player starts and ends, choosing music is answered as if the user had closed the list.
#include "dialogs.h"
#include <algorithm>

namespace tmx::rt {
static const u64 MUSIC_BAD = 0xFFFFFFFF8002C102ull, MUSIC_NO_CONTENT = 0xFFFFFFFF8002C104ull, MUSIC_NOT_STARTED = 0xFFFFFFFF8002C1FFull;
enum Event : u32 { INITIALIZED = 1, FINALIZED, CHOSEN, COMMAND_DONE, VOLUME_DONE }; enum : u32 { CANCELED = 1 }; enum : u32 { STOP = 0, LAST_COMMAND = 6 };
static SRWLOCK music_lock = SRWLOCK_INIT; static u32 callback, user; static float volume = 1;
static u64 answer(Event e, u64 result) { AcquireSRWLockExclusive(&music_lock); u32 f = callback, x = user; if (e == FINALIZED) callback = 0; ReleaseSRWLockExclusive(&music_lock); if (!f) return MUSIC_NOT_STARTED; at_check_callback([=](Ppu& c) { guest_call(c, f, { (u64)e, (u32)result, x }); }); return OK; }
static u64 start(u32 f, u32 x) { AcquireSRWLockExclusive(&music_lock); callback = f; user = x; ReleaseSRWLockExclusive(&music_lock); return answer(INITIALIZED, OK); }
LIB(cellMusicInitialize2) { if (A(0) || A(1) < 16 || A(1) > 255 || !A(2)) return MUSIC_BAD; return start(A(2), A(3)); }   // (normal mode, SPU priority, function, user)
LIB(cellMusicInitialize2SystemWorkload) { if (A(0) || !A(1) || !A(3) || !A(4)) return MUSIC_BAD; return start(A(1), A(2)); }   // (normal mode, function, user, SPURS, priorities, attribute)
LIB(cellMusicFinalize2) { answer(FINALIZED, OK); return OK; }         // the game waits for the event
LIB(cellMusicSelectContents2) { return answer(CHOSEN, CANCELED); }
LIB(cellMusicSetPlaybackCommand2) { if (A(0) > LAST_COMMAND) return MUSIC_BAD; return answer(COMMAND_DONE, A(0) == STOP ? (u64)OK : MUSIC_NO_CONTENT); }   // nothing plays, so it can always be stopped
LIB(cellMusicSetVolume2) { if (!callback) return MUSIC_NOT_STARTED; volume = (float)std::clamp(c.f[1], 0.0, 1.0); return answer(VOLUME_DONE, OK); }
LIB(cellMusicGetVolume2) { if (!A(0)) return MUSIC_BAD; u32 x; memcpy(&x, &volume, 4); st32(m + A(0), x); return OK; }
}
