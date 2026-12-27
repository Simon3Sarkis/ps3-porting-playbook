// cellMic: a console with no microphone plugged in. The library starts and ends, a queue for its news may be registered, and there never are any. The error numbers are from memory, not checked
#include "rt.h"
namespace tmx::rt {
enum : u64 { MIC_ALREADY_INIT = 0xFFFFFFFF80140101ull, MIC_NOT_INIT = 0xFFFFFFFF80140103ull, MIC_PARAM = 0xFFFFFFFF80140104ull, MIC_NOT_OPEN = 0xFFFFFFFF80140107ull, MIC_NO_DEVICE = 0xFFFFFFFF8014010Eull };
static std::atomic<bool> mic_on;
LIB(cellMicInit) { return mic_on.exchange(true) ? MIC_ALREADY_INIT : (u64)OK; }
LIB(cellMicEnd) { return mic_on.exchange(false) ? (u64)OK : MIC_NOT_INIT; }
LIB(cellMicIsAttached) { return 0; }                                  // the game takes everything but 0 for "yes", an error too
LIB(cellMicIsOpen) { return 0; }
LIB(cellMicOpen) { return mic_on ? MIC_NO_DEVICE : MIC_NOT_INIT; }
LIB(cellMicSetNotifyEventQueue) { return mic_on ? (u64)OK : MIC_NOT_INIT; }
LIB(cellMicRemoveNotifyEventQueue) { return mic_on ? (u64)OK : MIC_NOT_INIT; }
static u64 closed_mic() { return mic_on ? MIC_NOT_OPEN : MIC_NOT_INIT; }      // nothing can be open
LIB(cellMicClose) { return closed_mic(); }
LIB(cellMicStart) { return closed_mic(); }
LIB(cellMicStop) { return closed_mic(); }
LIB(cellMicReset) { return closed_mic(); }
LIB(cellMicRead) { return closed_mic(); }
LIB(cellMicReadDsp) { return closed_mic(); }
LIB(cellMicSetSignalAttr) { return closed_mic(); }                     // (device, what, value*)
LIB(cellMicGetSignalState) { return closed_mic(); }
LIB(cellMicGetType) { return !mic_on ? MIC_NOT_INIT : A(1) ? MIC_NO_DEVICE : MIC_PARAM; }
}
