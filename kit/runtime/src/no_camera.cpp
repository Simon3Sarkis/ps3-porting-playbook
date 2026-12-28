// A console without a camera and without a motion controller, which is what a PC is to a game that knows both: cellCamera and libgem (cellGem). Setting up works, and then nobody is there: no camera is found, no controller is
// connected. A game goes on with its ordinary controllers then. What needs one of the two answers that it is missing; nothing is pretended.
// The error numbers are from memory, but for 80121803 (UpdateStart without a picture: a game was read that waits for just this one). What would need a real camera (pictures into a buffer, colours, calibrating) says "not connected", too.
#include "rt.h"
namespace tmx::rt {
constexpr u64 CAMERA_NOT_INIT = 0xFFFFFFFF80140803ull, CAMERA_NOT_OPEN = 0xFFFFFFFF80140806ull, CAMERA_NOT_FOUND = 0xFFFFFFFF80140807ull;
constexpr u64 GEM_UNINITIALIZED = 0xFFFFFFFF80121801ull, GEM_ALREADY = 0xFFFFFFFF80121802ull, GEM_NO_PICTURE = 0xFFFFFFFF80121803ull, GEM_NOT_CONNECTED = 1;
static std::atomic<bool> camera_on, gem_on; static std::atomic<u32> gem_most;
LIB(cellCameraInit) { if (!camera_on.exchange(true)) log("the game looks for a camera: there is none"); return OK; }
LIB(cellCameraEnd) { return camera_on.exchange(false) ? OK : CAMERA_NOT_INIT; }
static u64 no_camera() { return camera_on ? CAMERA_NOT_FOUND : CAMERA_NOT_INIT; }      // which camera, open it
static u64 not_open() { return camera_on ? CAMERA_NOT_OPEN : CAMERA_NOT_INIT; }        // everything that needs an open one
LIB(cellCameraGetType) { return no_camera(); }
LIB(cellCameraOpenEx) { return no_camera(); }
LIB(cellCameraIsOpen) { return 0; }
LIB(cellCameraIsAttached) { return 0; }
LIB(cellCameraIsStarted) { return 0; }
LIB(cellCameraClose) { return not_open(); }
LIB(cellCameraStart) { return not_open(); }
LIB(cellCameraStop) { return not_open(); }
LIB(cellCameraReset) { return not_open(); }
LIB(cellCameraRead) { return not_open(); }
LIB(cellCameraReadEx) { return not_open(); }
LIB(cellCameraGetBufferSize) { return not_open(); }
LIB(cellCameraGetBufferInfoEx) { return not_open(); }
LIB(cellCameraSetAttribute) { return not_open(); }
LIB(cellCameraSetNotifyEventQueue2) { return camera_on ? OK : CAMERA_NOT_INIT; }      // it would be told when a camera is plugged in: never
LIB(cellCameraRemoveNotifyEventQueue2) { return camera_on ? OK : CAMERA_NOT_INIT; }

LIB(cellGemGetMemorySize) { return A(0) >= 1 && A(0) <= 4 ? 0x20000 : GEM_NO_PICTURE; }      // (controllers): the memory that the library wants from the game. Ours needs none; a small honest piece
LIB(cellGemInit) { if (gem_on.exchange(true)) return GEM_ALREADY; gem_most = A(0) ? (u32)ld32(m + A(0) + 4) : 0; log("the game looks for motion controllers (up to %u): there are none", gem_most.load()); return OK; }      // ({ version, controllers, .. }*)
LIB(cellGemEnd) { return gem_on.exchange(false) ? OK : GEM_UNINITIALIZED; }
LIB(cellGemGetInfo) {  // { most, connected, runs, a word, state[4], port[4] }: the game goes through as many as are connected
    if (!gem_on) return GEM_UNINITIALIZED; if (!A(0)) return GEM_NO_PICTURE; memset(m + A(0), 0, 0x28); st32(m + A(0), gem_most.load()); return OK;
}
LIB(cellGemUpdateStart) { return gem_on ? GEM_NO_PICTURE : GEM_UNINITIALIZED; }
static u64 not_connected() { return gem_on ? GEM_NOT_CONNECTED : GEM_UNINITIALIZED; }
LIB(cellGemUpdateFinish) { return gem_on ? GEM_NO_PICTURE : GEM_UNINITIALIZED; }
LIB(cellGemConvertVideoStart) { return gem_on ? GEM_NO_PICTURE : GEM_UNINITIALIZED; }
LIB(cellGemConvertVideoFinish) { return gem_on ? GEM_NO_PICTURE : GEM_UNINITIALIZED; }
LIB(cellGemPrepareCamera) { return gem_on ? OK : GEM_UNINITIALIZED; }
LIB(cellGemPrepareVideoConvert) { return gem_on ? OK : GEM_UNINITIALIZED; }
LIB(cellGemTrackHues) { return gem_on ? OK : GEM_UNINITIALIZED; }
LIB(cellGemGetState) { return not_connected(); }
LIB(cellGemGetImageState) { return not_connected(); }
LIB(cellGemGetStatusFlags) { return not_connected(); }
LIB(cellGemClearStatusFlags) { return not_connected(); }
LIB(cellGemReset) { return not_connected(); }
LIB(cellGemCalibrate) { return not_connected(); }
LIB(cellGemInvalidateCalibration) { return not_connected(); }
LIB(cellGemEnableMagnetometer) { return not_connected(); }
LIB(cellGemSetRumble) { return not_connected(); }
LIB(cellGemSetYaw) { return not_connected(); }
LIB(cellGemReadExternalPortDeviceInfo) { return not_connected(); }
}
