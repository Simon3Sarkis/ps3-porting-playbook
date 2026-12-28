// More questions to the PlayStation Network of a signed-out console: ways between players, entitlements, limits of an account. Each is answered at once with an error, and nothing is written
#include "test.h"
#include "game.h"
#include <utility>
static void np_more(Ppu& c) { const auto was = std::exchange(game.network_started, nullptr); struct Back { void (*f)(u8*); ~Back() { game.network_started = f; } } back_to{ was };      // what a game does there needs its program, which is not in memory here
    u32 pool = mem(0x20000), q = mem(256), id = str("NPWR00000"), back = str("x"); memset(g + q, 0xEE, 256); auto clean = [&] { for (u32 i = 0; i < 256; i++) if (g[q + i] != 0xEE) return false; return true; }; CHECK((s64)L(sceNpSignalingCreateCtx, q, back, 0, q + 64) < 0); if (L(sceNp2Init, 0x20000, pool)) { L(sceNp2Term); CHECK(!L(sceNp2Init, 0x20000, pool)); }
    CHECK((u32)L(sceNpSignalingCreateCtx, q, back, 0, q + 64) == 0x8002AA0C); CHECK((u32)L(sceNpSignalingCreateCtx, 0, back, 0, q) == 0x8002A815); for (u64 r : { L(sceNpSignalingDestroyCtx, 1), L(sceNpSignalingAddExtendedHandler, 1, back, 0), L(sceNpSignalingSetCtxOpt, 1, 1, 1), L(sceNpSignalingGetLocalNetInfo, 1, q), L(sceNpSignalingActivateConnection, 1, q, q + 64), L(sceNpSignalingDeactivateConnection, 1, 1), L(sceNpSignalingGetConnectionStatus, 1, 1, q, 0, 0), L(sceNpSignalingGetConnectionInfo, 1, 1, 1, q) }) CHECK((u32)r == 0x8002A805);
    CHECK((s64)L(sceNpManagerGetContentRatingFlag, q, q + 4) < 0); CHECK((s64)L(sceNpManagerGetChatRestrictionFlag, q) < 0); CHECK((s64)L(sceNpManagerGetEntitlementIdList, q, 4) < 0); CHECK((s64)L(sceNpManagerGetEntitlementById, id, q) < 0);
    CHECK((u32)L(sceNpBasicSetPresenceDetails2, q, 1) == 0x8002A66D); CHECK(!L(sceNpBasicRegisterContextSensitiveHandler, id, back, 0)); CHECK(!L(sceNpBasicSetPresenceDetails2, q, 1)); CHECK((s64)L(sceNpBasicSendMessage, q, q, 4) < 0); CHECK((s64)L(sceNpBasicGetFriendPresenceByNpId, q, q + 64, 0) < 0);
    CHECK((s64)L(sceNpUtilBandwidthTestAbort) < 0); CHECK(!L(sceNpUtilBandwidthTestInitStart, 1000, 0x4000)); CHECK(!L(sceNpUtilBandwidthTestAbort)); CHECK(!L(sceNpUtilBandwidthTestShutdown, 0)); CHECK(clean()); CHECK(!L(sceNpBasicUnregisterHandler)); CHECK(!L(sceNp2Term));
}
static Test t1("npmore", np_more);
