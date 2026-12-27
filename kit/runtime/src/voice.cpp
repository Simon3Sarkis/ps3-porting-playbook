// cellVoice without a microphone and without anybody at the other end: ports can be made, connected and read, but no voice data ever comes out of them.
// The game starts this library when an online or local-network match begins. Its voice thread asks every 16 ms how many bytes the port to the network
// has and waits 32 ms for an event, which it only takes out of the queue.
#include "rt.h"
namespace tmx::rt {
constexpr u64 VOICE_NOT_INIT = 0xFFFFFFFF80310801ull, VOICE_INITIALIZED = 0xFFFFFFFF80310802ull, VOICE_ARGUMENT = 0xFFFFFFFF80310805ull, VOICE_TOPOLOGY = 0xFFFFFFFF80310807ull, VOICE_RESOURCE = 0xFFFFFFFF80310808ull, VOICE_DETACHED = 0xFFFFFFFF8031080Bull, VOICE_EVENT_QUEUE = 0xFFFFFFFF8031080Full;
enum : u32 { IN_MIC, IN_PCM, IN_VOICE, OUT_PCM, OUT_VOICE, OUT_SECONDARY, KINDS };
enum : u32 { IDLE = 0, READY = 1, RUNNING = 3, SERVICE_ATTACHED = 8, SERVICE_DETACHED = 16, ROOM = 1024 };   // ROOM: what a port to the headset takes at once; nobody listens, so it is empty again immediately
namespace { struct VoicePort { u32 kind; std::vector<u32> edges; }; struct VoiceHold { VoiceHold(); ~VoiceHold(); }; }
static SRWLOCK voice_lock = SRWLOCK_INIT; static bool ready, started; static u32 made; static std::map<u32, VoicePort> voice_ports; static std::vector<std::pair<u64, u64>> listeners;   // { queue key, source }
VoiceHold::VoiceHold() { AcquireSRWLockExclusive(&voice_lock); } VoiceHold::~VoiceHold() { ReleaseSRWLockExclusive(&voice_lock); }
#define VOICE VoiceHold hold; if (!ready) return VOICE_NOT_INIT
static VoicePort* port(u32 id) { auto i = voice_ports.find(id & 0xFFFF); return i == voice_ports.end() ? nullptr : &i->second; }
static VoicePort* input(u32 id) { VoicePort* p = port(id); return p && p->kind < OUT_PCM ? p : nullptr; }
static VoicePort* output(u32 id) { VoicePort* p = port(id); return p && p->kind >= OUT_PCM ? p : nullptr; }
static void tell(u64 what) { for (auto& [key, source] : listeners) if (u32 q = event_queue_by_key(key)) event_send(q, source, what, 0, 0); }
static void stop_service() { if (started) { started = false; tell(SERVICE_DETACHED); } }
LIB(cellVoiceInit) { VoiceHold hold; if (ready) return VOICE_INITIALIZED; if (!A(0)) return VOICE_ARGUMENT; ready = true; return OK; }
LIB(cellVoiceEnd) { VOICE; stop_service(); voice_ports.clear(); listeners.clear(); made = 0; ready = false; return OK; }
LIB(cellVoiceStart) { VOICE; if (!started) { started = true; tell(SERVICE_ATTACHED); } return OK; }
LIB(cellVoiceStop) { VOICE; stop_service(); return OK; }

LIB(cellVoiceCreateNotifyEventQueue) {  // (id*, key*)
    VOICE; for (u64 key = 0x80004D494F323285ull, end = key + 10; key < end; key++) { u32 id; u64 r = event_queue_create(&id, 0x40, key, "cvoice\0\0"); if (r == EEXIST_) continue; if (r) return r; st32(m + A(0), id); st64(m + A(1), key); return OK; } return VOICE_EVENT_QUEUE;
}
LIB(cellVoiceSetNotifyEventQueue) { VOICE; if (!event_queue_by_key(A64(0))) return VOICE_EVENT_QUEUE; static u32 sources; listeners.push_back({ A64(0), A64(1) ? A64(1) : 0x0100050100000000ull | ++sources }); return OK; }
LIB(cellVoiceRemoveNotifyEventQueue) { VOICE; return std::erase_if(listeners, [&](auto& l) { return l.first == A64(0); }) ? OK : VOICE_EVENT_QUEUE; }

LIB(cellVoiceCreatePort) {  // (id*, { kind, silence below(16), mute(16), volume, bit rate or format or player })
    VOICE; if (!A(1)) return VOICE_ARGUMENT; u32 p = A(1), kind = (u32)ld32(m + p), extra = (u32)ld32(m + p + 12); if (kind >= KINDS) return VOICE_ARGUMENT;
    if (kind == IN_VOICE || kind == OUT_VOICE) { bool known = false; for (u32 rate : { 3850, 4650, 5700, 7300, 14400, 16000, 22533 }) known |= rate == extra; if (!known) return VOICE_ARGUMENT; }
    if ((kind == IN_PCM || kind == OUT_PCM) && ld32(m + p + 20) > 5) return VOICE_ARGUMENT;
    if (voice_ports.size() >= 128) return VOICE_RESOURCE; u32 id; do id = (made % 0x7F + 1) << 8 | made % 0xA0, made++; while (voice_ports.count(id));   // never 0, which the game takes for "no port"
    voice_ports[id] = { kind, {} }; st32(m + A(0), id); return OK;
}
LIB(cellVoiceDeletePort) { VOICE; u32 id = A(0) & 0xFFFF; if (!voice_ports.erase(id)) return VOICE_TOPOLOGY; for (auto& [_, p] : voice_ports) std::erase(p.edges, id); return OK; }
LIB(cellVoiceResetPort) { VOICE; return port(A(0)) ? OK : VOICE_TOPOLOGY; }   // there is never anything in one
LIB(cellVoiceSetMuteFlag) { VOICE; return port(A(0)) ? OK : VOICE_TOPOLOGY; }      // (id, mute): nothing is ever heard from a port, muted or not
LIB(cellVoiceConnectIPortToOPort) { VOICE; u32 i = A(0) & 0xFFFF, o = A(1) & 0xFFFF; VoicePort *a = input(i), *b = output(o); if (!a || !b) return VOICE_TOPOLOGY; std::erase(a->edges, o); std::erase(b->edges, i); a->edges.push_back(o); b->edges.push_back(i); return OK; }
LIB(cellVoiceDisconnectIPortFromOPort) { VOICE; u32 i = A(0) & 0xFFFF, o = A(1) & 0xFFFF; VoicePort *a = input(i), *b = output(o); if (!a || !b || !std::erase(a->edges, o)) return VOICE_TOPOLOGY; std::erase(b->edges, i); return OK; }
LIB(cellVoiceGetPortInfo) {  // (id, { kind, state, connections(16), their ids*, bytes, bytes per frame })
    VOICE; VoicePort* p = port(A(0)); if (!p) return VOICE_TOPOLOGY; if (!started) return VOICE_DETACHED; u32 o = A(1), n = (u32)p->edges.size(), to = (u32)ld32(m + o + 12);
    st32(m + o, p->kind); st32(m + o + 4, n ? RUNNING : READY); st16(m + o + 8, n); if (to) for (u32 i = 0; i < n; i++) st32(m + to + 4 * i, p->edges[i]); st32(m + o + 16, p->kind == IN_PCM || p->kind == IN_VOICE ? ROOM : 0); st32(m + o + 20, 0); return OK;   // the frame size is not known; the game does not read it
}
LIB(cellVoiceWriteToIPort) { VOICE; VoicePort* p = input(A(0)); if (!p || p->kind == IN_MIC) return VOICE_TOPOLOGY; if (!A(1) || !A(2)) return VOICE_ARGUMENT; if (!started) return VOICE_DETACHED; if (ld32(m + A(2)) > ROOM) st32(m + A(2), ROOM); return OK; }
LIB(cellVoiceReadFromOPort) { VOICE; if (!output(A(0))) return VOICE_TOPOLOGY; if (!started) return VOICE_DETACHED; if (A(2)) st32(m + A(2), 0); return OK; }
}
