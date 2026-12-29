// The PlayStation Network libraries of a console on which nobody is signed in, and never will be: the port does not use the network. The libraries start and
// stop as usual; whatever needs an account or a server answers at once with the error of a signed-out console, so the game never waits for something that cannot come.
#include "game.h"
#include "rt.h"

namespace tmx::rt {
enum NpError : u64 {
#define E_(name, n) name = 0xFFFFFFFF00000000ull | n
    E_(NP_NOT_INITIALIZED, 0x8002AA01), E_(NP_ALREADY_INITIALIZED, 0x8002AA02), E_(NP_INVALID_ARGUMENT, 0x8002AA03), E_(NP_ID_NOT_FOUND, 0x8002AA06), E_(NP_INVALID_STATE, 0x8002AA0A), E_(NP_OFFLINE, 0x8002AA0C), E_(NP_INSUFFICIENT_BUFFER, 0x8002AA0F),
    E_(BASIC_NOT_INITIALIZED, 0x8002A662), E_(BASIC_INVALID_ARGUMENT, 0x8002A665), E_(BASIC_NO_EVENT, 0x8002A66A), E_(BASIC_EXCEEDS_MAX, 0x8002A66B), E_(BASIC_NOT_REGISTERED, 0x8002A66D), E_(BASIC_INVALID_DATA_ID, 0x8002A673), E_(BASIC_NOT_CONNECTED, 0x8002A678),
    E_(COMMUNITY_ALREADY_INITIALIZED, 0x8002A101), E_(COMMUNITY_NOT_INITIALIZED, 0x8002A102), E_(COMMUNITY_TOO_MANY_OBJECTS, 0x8002A107), E_(COMMUNITY_INSUFFICIENT_ARGUMENT, 0x8002A1A1), E_(COMMUNITY_INVALID_ID, 0x8002A1A3), E_(COMMUNITY_INVALID_ONLINE_ID, 0x8002A1A4),
    E_(UTIL_INVALID_ARGUMENT, 0x8002AB01), E_(UTIL_NOT_MATCH, 0x8002AB0F),
    E_(COMMERCE_NOT_INITIALIZED, 0x80023001), E_(COMMERCE_ALREADY_INITIALIZED, 0x80023002), E_(COMMERCE_INVALID_ARGUMENT, 0x80023003), E_(COMMERCE_UNSUPPORTED_VERSION, 0x80023004), E_(COMMERCE_CTX_NOT_FOUND, 0x8002300C),
    E_(DRM_INVALID_PARAM, 0x80029502), E_(DRM_UNKNOWN_VERSION, 0x8002951A), E_(DRM_LICENSE_NOT_FOUND, 0x80029521), E_(DRM_FORMAT, 0x80029530),
    E_(EULA_INVALID_ARGUMENT, 0x8002E501), E_(SIGNALING_CTX_NOT_FOUND, 0x8002A805), E_(SIGNALING_INVALID_ARGUMENT, 0x8002A815),
#undef E_
};
static SRWLOCK np_lock = SRWLOCK_INIT; struct NpLock { NpLock() { AcquireSRWLockExclusive(&np_lock); } ~NpLock() { ReleaseSRWLockExclusive(&np_lock); } NpLock(const NpLock&) = delete; };
static bool np_on, basic_on;                                          // the library, the handler for messages and friends

LIB(sceNp2Init) {                                                     // (pool size, pool): the game gives the least there is, 128 KB
    NpLock l; if (np_on) return NP_ALREADY_INITIALIZED; if (!A(0) || !A(1)) return NP_INVALID_ARGUMENT; if (A(0) < 0x20000) return NP_INSUFFICIENT_BUFFER; np_on = true; log("PlayStation Network: signed out, the port never connects");
    if (game.network_started) game.network_started(m); return OK;
}
LIB(sceNp2Term) { NpLock l; if (!np_on) return NP_NOT_INITIALIZED; np_on = basic_on = false; return OK; }

LIB(sceNpInit) { return lib_sceNp2Init(c, m); }                         // the older library: the same two arguments
LIB(sceNpTerm) { return lib_sceNp2Term(c, m); }

// ---- manager: who is signed in. The callback is only called when that changes, which it never does.
#define MANAGER(name, bad_argument, answer) LIB(name) { NpLock l; if (!np_on) return NP_NOT_INITIALIZED; if (bad_argument) return NP_INVALID_ARGUMENT; answer; }
MANAGER(sceNpManagerRegisterCallback, !A(0), return OK)
MANAGER(sceNpManagerUnregisterCallback, false, return OK)
MANAGER(sceNpManagerGetStatus, !A(0), st32(m + A(0), ~0u); return OK)  // SCE_NP_MANAGER_STATUS_OFFLINE
MANAGER(sceNpManagerGetCachedInfo, !A(1), return ENOENT_)             // (user, info*): what was kept from the last sign-in. This user has no PSN account; the game says so and leaves its online menu.
MANAGER(sceNpManagerGetAvatarUrl, !A(0), return NP_OFFLINE)
MANAGER(sceNpManagerGetNpId, !A(0), return NP_OFFLINE)
MANAGER(sceNpManagerGetNetworkTime, !A(0), return NP_OFFLINE)
MANAGER(sceNpManagerGetAccountRegion, !A(0) || !A(1), return NP_OFFLINE)
MANAGER(sceNpManagerRequestTicket2, !A(0) || !A(2), return NP_OFFLINE)
MANAGER(sceNpManagerRequestTicket, !A(0) || !A(1), return NP_OFFLINE)       // (player, service, cookie, its size, entitlement, how many): without the version that the 2 has in front
MANAGER(sceNpManagerGetTicket, !A(1), return NP_INVALID_STATE)        // no ticket has come
MANAGER(sceNpManagerGetTicketParam, !A(1), return NP_INVALID_STATE)
MANAGER(sceNpManagerGetContentRatingFlag, !A(0) || !A(1), return NP_OFFLINE)      // (restricted*, age*) of an account
MANAGER(sceNpManagerGetChatRestrictionFlag, !A(0), return NP_OFFLINE)
MANAGER(sceNpManagerGetEntitlementIdList, false, return NP_INVALID_STATE)     // what a ticket brought: none came
MANAGER(sceNpManagerGetEntitlementById, !A(0), return NP_INVALID_STATE)
MANAGER(sceNpManagerSubSignin, !A(1), return NP_OFFLINE)              // (user, callback, argument, flags) for a second player: refused at once, because after OK the game waits for the callback
MANAGER(sceNpManagerSubSignout, !A(0), return NP_ID_NOT_FOUND)

// ---- basic: presence, friends, messages
#define BASIC(name, bad_argument, answer) LIB(name) { NpLock l; if (!np_on) return BASIC_NOT_INITIALIZED; if (!basic_on) return BASIC_NOT_REGISTERED; if (bad_argument) return BASIC_INVALID_ARGUMENT; return answer; }
LIB(sceNpBasicRegisterContextSensitiveHandler) { NpLock l; if (!np_on) return BASIC_NOT_INITIALIZED; if (basic_on) return BASIC_EXCEEDS_MAX; if (!A(0) || !A(1)) return BASIC_INVALID_ARGUMENT; basic_on = true; return OK; }
LIB(sceNpBasicRegisterHandler) { return lib_sceNpBasicRegisterContextSensitiveHandler(c, m); }                    // the same arguments; its handler is told a little less, and it is never called
LIB(sceNpBasicUnregisterHandler) { NpLock l; if (!np_on) return BASIC_NOT_INITIALIZED; if (!basic_on) return BASIC_NOT_REGISTERED; basic_on = false; return OK; }
BASIC(sceNpBasicGetEvent, !A(0) || !A(1) || !A(2) || !A(3), BASIC_NO_EVENT)
BASIC(sceNpBasicSetPresence, A(1) && !A(0), A(1) > 128 ? BASIC_EXCEEDS_MAX : (u64)OK)   // would be shown to friends after signing in
BASIC(sceNpBasicSetPresenceDetails2, !A(0), OK)
BASIC(sceNpBasicSendMessage, !A(0) || !A(1), BASIC_NOT_CONNECTED)
BASIC(sceNpBasicGetFriendPresenceByNpId, !A(0) || !A(1), NP_ID_NOT_FOUND)       // (who, state*, options)
BASIC(sceNpBasicSendMessageGui, !A(0), BASIC_NOT_CONNECTED)
BASIC(sceNpBasicAddBlockListEntry, !A(0), BASIC_NOT_CONNECTED)
BASIC(sceNpBasicAddPlayersHistoryAsync, !A(0), BASIC_NOT_CONNECTED)
BASIC(sceNpBasicRecvMessageAttachmentLoad, !A(1) || !A(2), BASIC_INVALID_DATA_ID)       // (which, buffer, size*): the game was not started from an invitation
BASIC(sceNpBasicGetFriendListEntryCount, !A(0), NP_ID_NOT_FOUND)     // the lists belong to an account
BASIC(sceNpBasicGetFriendPresenceByIndex, !A(1) || !A(2), NP_ID_NOT_FOUND)      // (which, who*, state*, options)
BASIC(sceNpBasicAddFriend, !A(0), BASIC_NOT_CONNECTED)
BASIC(sceNpBasicAbortGui, false, BASIC_NOT_CONNECTED)                // no window for messages is open
BASIC(sceNpBasicRecvMessageCustom, false, BASIC_NOT_CONNECTED)
BASIC(sceNpBasicGetCustomInvitationEntryCount, !A(0), NP_ID_NOT_FOUND)
BASIC(sceNpBasicGetFriendPresenceByIndex2, !A(1) || !A(2), NP_ID_NOT_FOUND)
BASIC(sceNpBasicGetFriendPresenceByNpId2, !A(0) || !A(1), NP_ID_NOT_FOUND)
BASIC(sceNpBasicGetBlockListEntryCount, !A(0), NP_ID_NOT_FOUND)
BASIC(sceNpBasicGetBlockListEntry, !A(1), NP_ID_NOT_FOUND)
BASIC(sceNpBasicGetPlayersHistoryEntryCount, !A(1), NP_ID_NOT_FOUND)
BASIC(sceNpBasicGetMessageEntryCount, !A(1), NP_ID_NOT_FOUND)      // (kind, number*)
BASIC(sceNpBasicGetPlayersHistoryEntry, !A(2), NP_ID_NOT_FOUND)

LIB(sceNpCustomMenuRegisterActions) { NpLock l; return np_on ? (u64)OK : NP_NOT_INITIALIZED; }      // entries for the menu of a friend, which nobody opens here

// ---- clans: the library starts and gives out requests, and each one is refused: nobody is signed in. The numbers of its errors are from memory
static bool clans_on; static u32 clan_requests;                       // a bit for each request that is open, numbers from 1 on
constexpr u64 CLANS_ALREADY = 0xFFFFFFFF80022701ull, CLANS_NOT_INITIALIZED = 0xFFFFFFFF80022702ull, CLANS_EXCEEDS_MAX = 0xFFFFFFFF80022705ull, CLANS_INVALID_ARGUMENT = 0xFFFFFFFF80022707ull;
LIB(sceNpClansInit) { NpLock l; if (!np_on) return NP_NOT_INITIALIZED; if (clans_on) return CLANS_ALREADY; clans_on = true; clan_requests = 0; return OK; }
LIB(sceNpClansTerm) { NpLock l; if (!clans_on) return CLANS_NOT_INITIALIZED; clans_on = false; return OK; }
LIB(sceNpClansCreateRequest) { NpLock l; if (!clans_on) return CLANS_NOT_INITIALIZED; if (!A(0)) return CLANS_INVALID_ARGUMENT; for (u32 i = 0; i < 32; i++) if (!(clan_requests >> i & 1)) { clan_requests |= 1u << i; st32(m + A(0), i + 1); return OK; } return CLANS_EXCEEDS_MAX; }
static bool clan_request(u32 n) { return n && n <= 32 && clan_requests >> (n - 1) & 1; }
LIB(sceNpClansDestroyRequest) { NpLock l; if (!clans_on) return CLANS_NOT_INITIALIZED; if (!clan_request(A(0))) return CLANS_INVALID_ARGUMENT; clan_requests &= ~(1u << (A(0) - 1)); return OK; }
static u64 clan_ask(u32 n) { NpLock l; return !clans_on ? CLANS_NOT_INITIALIZED : !clan_request(n) ? CLANS_INVALID_ARGUMENT : NP_OFFLINE; }
LIB(sceNpClansUpdateClanInfo) { return clan_ask(A(0)); }
LIB(sceNpClansSearchByProfile) { return clan_ask(A(0)); }
LIB(sceNpClansSearchByName) { return clan_ask(A(0)); }
LIB(sceNpClansSendInvitation) { return clan_ask(A(0)); }
LIB(sceNpClansSendInvitationResponse) { return clan_ask(A(0)); }
LIB(sceNpClansCancelInvitation) { return clan_ask(A(0)); }
LIB(sceNpClansSendMembershipRequest) { return clan_ask(A(0)); }
LIB(sceNpClansSendMembershipResponse) { return clan_ask(A(0)); }
LIB(sceNpClansCancelMembershipRequest) { return clan_ask(A(0)); }
LIB(sceNpClansDisbandClan) { return clan_ask(A(0)); }
LIB(sceNpClansLeaveClan) { return clan_ask(A(0)); }
LIB(sceNpClansKickMember) { return clan_ask(A(0)); }
LIB(sceNpClansChangeMemberRole) { return clan_ask(A(0)); }
LIB(sceNpClansCreateClan) { return clan_ask(A(0)); }
LIB(sceNpClansGetClanInfo) { return clan_ask(A(0)); }
LIB(sceNpClansGetClanList) { return clan_ask(A(0)); }
LIB(sceNpClansGetMemberList) { return clan_ask(A(0)); }
LIB(sceNpClansUpdateMemberInfo) { return clan_ask(A(0)); }
LIB(sceNpClansUpdateAutoAcceptStatus) { return clan_ask(A(0)); }

// ---- score, lookup and title user storage: three libraries of one pattern. A title context holds transactions; a transaction runs one request, which is polled.
// The contexts are real, a request is refused when it starts. So no transaction ever has something to wait for: a poll says "finished" with that error.
struct Community {
    static const u32 TITLE = 1, TRANSACTION = 0x101; bool on = false; u32 titles = 0, transactions = 0;   // numbers from these on, one bit for each that is open
    static u64 open(u32& set, u32 base) { for (u32 i = 0; i < 32; i++) if (!(set >> i & 1)) { set |= 1u << i; return base + i; } return COMMUNITY_TOO_MANY_OBJECTS; }
    static bool has(u32 set, u32 base, u32 id) { return id >= base && id - base < 32 && set >> (id - base) & 1; }
    u64 init() { NpLock l; if (on) return COMMUNITY_ALREADY_INITIALIZED; if (!np_on) return NP_NOT_INITIALIZED; on = true; return OK; }
    u64 term() { NpLock l; if (!on) return COMMUNITY_NOT_INITIALIZED; on = false; titles = transactions = 0; return OK; }
    u64 open_title(u32 id, u32 key, u32 player) { NpLock l; if (!on) return COMMUNITY_NOT_INITIALIZED; if (!id || !key || !player) return COMMUNITY_INSUFFICIENT_ARGUMENT; return open(titles, TITLE); }
    u64 close_title(u32 id) { NpLock l; if (!on) return COMMUNITY_NOT_INITIALIZED; if (!has(titles, TITLE, id)) return COMMUNITY_INVALID_ID; titles &= ~(1u << (id - TITLE)); return OK; }
    u64 open_transaction(u32 title) { NpLock l; if (!on) return COMMUNITY_NOT_INITIALIZED; if (!has(titles, TITLE, title)) return COMMUNITY_INVALID_ID; return open(transactions, TRANSACTION); }
    u64 close_transaction(u32 id) { NpLock l; if (!on) return COMMUNITY_NOT_INITIALIZED; if (!has(transactions, TRANSACTION, id)) return COMMUNITY_INVALID_ID; transactions &= ~(1u << (id - TRANSACTION)); return OK; }
    u64 poll(u32 id, u32 result) { NpLock l; if (!on) return COMMUNITY_NOT_INITIALIZED; if (!has(transactions, TRANSACTION, id)) return COMMUNITY_INVALID_ID; if (result) st32(g + result, (u32)COMMUNITY_INVALID_ONLINE_ID); return OK; }
    u64 abort(u32 id) { NpLock l; return !on ? COMMUNITY_NOT_INITIALIZED : has(transactions, TRANSACTION, id) ? (u64)OK : COMMUNITY_INVALID_ID; }
    u64 request() { NpLock l; return on ? COMMUNITY_INVALID_ONLINE_ID : COMMUNITY_NOT_INITIALIZED; }
};
static Community score, lookup, storage;
#define COMMUNITY(library, x) \
    LIB(library##Init) { return x.init(); } LIB(library##Term) { return x.term(); } LIB(library##CreateTitleCtx) { return x.open_title(A(0), A(1), A(2)); } LIB(library##DestroyTitleCtx) { return x.close_title(A(0)); } \
    LIB(library##CreateTransactionCtx) { return x.open_transaction(A(0)); } LIB(library##DestroyTransactionCtx) { return x.close_transaction(A(0)); } LIB(library##PollAsync) { return x.poll(A(0), A(1)); }
COMMUNITY(sceNpScore, score)
COMMUNITY(sceNpTus, storage)
LIB(sceNpLookupInit) { return lookup.init(); }
LIB(sceNpLookupTerm) { return lookup.term(); }
LIB(sceNpLookupCreateTitleCtx) { return lookup.open_title(A(0), A(0), A(1)); }   // no signing key here: (communication id, player)
LIB(sceNpLookupDestroyTitleCtx) { return lookup.close_title(A(0)); }
LIB(sceNpLookupCreateTransactionCtx) { return lookup.open_transaction(A(0)); }
LIB(sceNpLookupDestroyTransactionCtx) { return lookup.close_transaction(A(0)); }
LIB(sceNpLookupAbortTransaction) { return lookup.abort(A(0)); }
LIB(sceNpLookupUserProfileAsync) { return lookup.request(); }
LIB(sceNpLookupPollAsync) { return lookup.poll(A(0), A(1)); }
LIB(sceNpScoreAbortTransaction) { return score.abort(A(0)); }
#define REQUEST(name, x) LIB(name) { return x.request(); }
REQUEST(sceNpScoreRecordScoreAsync, score) REQUEST(sceNpScoreGetRankingByNpIdAsync, score) REQUEST(sceNpScoreGetRankingByRangeAsync, score)
REQUEST(sceNpLookupNpId, lookup) REQUEST(sceNpLookupNpIdAsync, lookup) REQUEST(sceNpLookupUserProfile, lookup) REQUEST(sceNpLookupTitleSmallStorageAsync, lookup)
REQUEST(sceNpTusSetMultiSlotVariableAsync, storage) REQUEST(sceNpTusSetMultiSlotVariableVUserAsync, storage) REQUEST(sceNpTusGetMultiSlotVariableAsync, storage) REQUEST(sceNpTusGetMultiSlotVariableVUserAsync, storage)
REQUEST(sceNpTusDeleteMultiSlotVariableAsync, storage) REQUEST(sceNpTusDeleteMultiSlotVariableVUserAsync, storage) REQUEST(sceNpTusSetDataAsync, storage) REQUEST(sceNpTusSetDataVUserAsync, storage)
REQUEST(sceNpTusGetDataAsync, storage) REQUEST(sceNpTusGetDataVUserAsync, storage) REQUEST(sceNpTusDeleteMultiSlotDataAsync, storage) REQUEST(sceNpTusDeleteMultiSlotDataVUserAsync, storage)

// ---- the shop: a context needs an account, so none exists and nothing can be bought or browsed
static bool commerce_on;
LIB(sceNpCommerce2Init) { NpLock l; if (commerce_on) return COMMERCE_ALREADY_INITIALIZED; if (!np_on) return NP_NOT_INITIALIZED; commerce_on = true; return OK; }
LIB(sceNpCommerce2Term) { NpLock l; commerce_on = false; return OK; }
// The shop as the games of 2007 ask for it: a session needs an account that is signed in, so there is never one, and what asks about a session finds none
LIB(sceNpCommerceCreateCtx) { return NP_OFFLINE; }
#define OLD_COMMERCE(name) LIB(name) { return COMMERCE_NOT_INITIALIZED; }
OLD_COMMERCE(sceNpCommerceDestroyCtx) OLD_COMMERCE(sceNpCommerceInitProductCategory) OLD_COMMERCE(sceNpCommerceDestroyProductCategory) OLD_COMMERCE(sceNpCommerceGetProductCategoryStart) OLD_COMMERCE(sceNpCommerceGetProductCategoryFinish)
OLD_COMMERCE(sceNpCommerceGetProductCategoryResult) OLD_COMMERCE(sceNpCommerceGetNumOfChildProductSku) OLD_COMMERCE(sceNpCommerceGetChildProductSkuInfo) OLD_COMMERCE(sceNpCommerceGetCurrencyInfo) OLD_COMMERCE(sceNpCommerceGetCurrencyCode)
OLD_COMMERCE(sceNpCommerceGetCurrencyDecimals) OLD_COMMERCE(sceNpCommerceDoCheckoutStartAsync) OLD_COMMERCE(sceNpCommerceDoCheckoutFinishAsync)
LIB(sceNpManagerGetOnlineId) { return A(0) ? NP_OFFLINE : NP_INVALID_ARGUMENT; }
LIB(sceNpManagerGetOnlineName) { return A(0) ? NP_OFFLINE : NP_INVALID_ARGUMENT; }
LIB(sceNpFriendlist) { return NP_OFFLINE; }                            // the list of friends is an account's
LIB(sceNpBasicAddPlayersHistory) { NpLock l; return basic_on ? (u64)OK : BASIC_NOT_REGISTERED; }      // whom one has met: nobody reads it here
LIB(sys_prx_unregister_library) { return OK; }
#define COMMERCE(name, bad_argument, answer) LIB(name) { NpLock l; if (!commerce_on) return COMMERCE_NOT_INITIALIZED; if (bad_argument) return COMMERCE_INVALID_ARGUMENT; return answer; }
COMMERCE(sceNpCommerce2CreateCtx, !A(1) || !A(4), A(0) > 2 ? COMMERCE_UNSUPPORTED_VERSION : NP_OFFLINE)   // (version, player, callback, argument, context*)
COMMERCE(sceNpCommerce2DestroyCtx, false, COMMERCE_CTX_NOT_FOUND)
COMMERCE(sceNpCommerce2DoProductBrowseStartAsync, !A(1), COMMERCE_CTX_NOT_FOUND)
COMMERCE(sceNpCommerce2DoProductBrowseFinishAsync, false, COMMERCE_CTX_NOT_FOUND)
COMMERCE(sceNpCommerce2DoProductCodeStartAsync, !A(2), COMMERCE_CTX_NOT_FOUND)
COMMERCE(sceNpCommerce2DoProductCodeFinishAsync, false, COMMERCE_CTX_NOT_FOUND)
COMMERCE(sceNpCommerce2ExecuteStoreBrowse, false, NP_OFFLINE)
COMMERCE(sceNpCommerce2SetBGDLAvailability, false, OK)                // downloads in the background may run: there are none

// ---- signaling: the ways between two players. A context belongs to a signed-in player, so none is ever made. (The numbers of its errors are from memory)
#define SIGNALING(name, bad_argument, answer) LIB(name) { NpLock l; if (!np_on) return NP_NOT_INITIALIZED; if (bad_argument) return SIGNALING_INVALID_ARGUMENT; return answer; }
SIGNALING(sceNpSignalingCreateCtx, !A(0) || !A(3), NP_OFFLINE)        // (player, handler, the game's own, context*)
SIGNALING(sceNpSignalingDestroyCtx, false, SIGNALING_CTX_NOT_FOUND)
SIGNALING(sceNpSignalingAddExtendedHandler, false, SIGNALING_CTX_NOT_FOUND)
SIGNALING(sceNpSignalingSetCtxOpt, false, SIGNALING_CTX_NOT_FOUND)
SIGNALING(sceNpSignalingGetLocalNetInfo, false, SIGNALING_CTX_NOT_FOUND)
SIGNALING(sceNpSignalingActivateConnection, false, SIGNALING_CTX_NOT_FOUND)
SIGNALING(sceNpSignalingDeactivateConnection, false, SIGNALING_CTX_NOT_FOUND)
SIGNALING(sceNpSignalingGetConnectionStatus, false, SIGNALING_CTX_NOT_FOUND)
SIGNALING(sceNpSignalingGetConnectionInfo, false, SIGNALING_CTX_NOT_FOUND)

// ---- tools
// Two players are the same if name, region and platform are; an empty platform means the PS3. SceNpId: name[16], 0, -[3], region[4], platform[4], -[8]
static bool same_player(const u8* a, const u8* b) {
    static const u8 ps3[4] = { 'p', 's', '3', 0 }; const u8 *pa = a[24] ? a + 24 : ps3, *pb = b[24] ? b + 24 : ps3; return !strncmp((const char*)a, (const char*)b, 16) && !memcmp(a + 20, b + 20, 4) && !memcmp(pa, pb, 4);
}
LIB(sceNpUtilCmpNpId) { return !A(0) || !A(1) ? UTIL_INVALID_ARGUMENT : same_player(m + A(0), m + A(1)) ? (u64)OK : UTIL_NOT_MATCH; }
static bool bandwidth_on;                                             // the test of the line is over as soon as it starts, without a line
LIB(sceNpUtilBandwidthTestInitStart) { NpLock l; if (bandwidth_on) return NP_ALREADY_INITIALIZED; bandwidth_on = true; return OK; }
LIB(sceNpUtilBandwidthTestGetStatus) { NpLock l; return bandwidth_on ? 2 : NP_NOT_INITIALIZED; }   // finished
LIB(sceNpUtilBandwidthTestShutdown) { NpLock l; if (!bandwidth_on) return NP_NOT_INITIALIZED; bandwidth_on = false; if (u32 r = A(0)) { memset(m + r, 0, 24); st32(m + r + 16, (u32)NP_OFFLINE); } return OK; }   // { up, down (f64, bits per second), result, - }
LIB(sceNpEulaAbort) { return OK; }                                    // nothing is ever under way
LIB(sceNpEulaShowCurrentEula) { return !A(0) || !A(3) ? EULA_INVALID_ARGUMENT : NP_OFFLINE; }      // (communication id, container, options, callback, argument)
LIB(sceNpUtilBandwidthTestAbort) { NpLock l; return bandwidth_on ? (u64)OK : NP_NOT_INITIALIZED; }
LIB(sceNpEulaCheckEulaStatus) { return !A(0) || !A(3) ? EULA_INVALID_ARGUMENT : NP_OFFLINE; }   // (communication id, version, options, callback, argument): an account's agreements are on the server

// ---- protected files. The licence is written in the open part of the file: free ones (the update's drmcheck.edat is one) need nothing else, bought ones need a licence file of
// the account that bought them (NAME.rap, which the player brings). The port has no such files: without the player's own, bought content is not available. Whether the caller's key fits is not checked: that takes a secret of the console.
struct HostFile { FILE* f; ~HostFile() { if (f) fclose(f); } bool read(u64 at, void* to, size_t n) { return !_fseeki64(f, (s64)at, SEEK_SET) && fread(to, 1, n, f) == n; } };
static bool find_licence(HostFile& f, u8* npd) {                      // the "NPD" block: at the start of data files, among the control blocks of programs
    if (!f.read(0, npd, 0x80)) return false; if (!memcmp(npd, "NPD", 4)) return true; if (memcmp(npd, "SCE", 4)) return false;
    u64 at = ld64(npd + 0x58), end = at + ld64(npd + 0x60); while (at < end) { u8 h[16]; if (!f.read(at, h, 16)) return false; u32 size = (u32)ld32(h + 4); if (ld32(h) == 3) return f.read(at + 16, npd, 0x80) && !memcmp(npd, "NPD", 4); if (size < 16) return false; at += size; } return false;
}
static u64 drm_available(u32 path) {
    if (!path) return DRM_INVALID_PARAM; std::string name = string_at(path); std::wstring w; if (u64 r = host_path(name, false, w)) return r; DWORD a = GetFileAttributesW(w.c_str()); if (a == INVALID_FILE_ATTRIBUTES) return ENOENT_; if (a & FILE_ATTRIBUTE_DIRECTORY) return EISDIR_;
    HostFile f{ _wfopen(w.c_str(), L"rb") }; if (!f.f) return EACCES_; u8 npd[0x80]; if (!find_licence(f, npd)) { log("licence of %s: not a protected file", name.c_str()); return DRM_FORMAT; }
    u32 version = (u32)ld32(npd + 4), licence = (u32)ld32(npd + 8); if (version > 4) return DRM_UNKNOWN_VERSION; if (licence < 1 || licence > 3) return DRM_FORMAT;   // 1 = asks the server, 2 = bought once, 3 = free
    if (ld64(npd + 0x70) || ld64(npd + 0x78)) stop("%s: its licence is limited in time, which is not written yet", name.c_str());
    bool ours = false; if (licence != 3) {                                // bought: the player brings the licence file of the console beside what they bought. It is only looked for, not read: nothing here is decrypted with it
        std::string id((const char*)npd + 0x10, strnlen((const char*)npd + 0x10, 0x30)); if (!id.empty() && id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") == id.npos) { std::wstring l; if (!host_path("/dev_hdd0/home/00000001/exdata/" + id + ".rap", false, l)) { const DWORD k = GetFileAttributesW(l.c_str()); ours = k != INVALID_FILE_ATTRIBUTES && !(k & FILE_ATTRIBUTE_DIRECTORY); } }
    }
    log("licence of %s: %s", name.c_str(), licence == 3 ? "free" : ours ? "bought, the player's licence file is there" : "has to be bought, there is none here"); return licence == 3 || ours ? (u64)OK : DRM_LICENSE_NOT_FOUND;
}
LIB(sceNpDrmIsAvailable) { return drm_available(A(1)); }              // (key*, path); the second one returns sooner on the console
LIB(sceNpDrmIsAvailable2) { return drm_available(A(1)); }

// ---- modules that the game loads itself. There is one, PsnEula.ppu.sprx: it asks whether the player has accepted the terms of use. It is so small that it is written here again.
LIB(cellSysmoduleLoadModuleEx) { static Native* f = find_library("cellSysmoduleLoadModule"); return f(c, m); }   // the further arguments say where the module may put itself
LIB(cellSysmoduleUnloadModuleEx) { static Native* f = find_library("cellSysmoduleUnloadModule"); return f(c, m); }
static const u32 PRX_ID = 0x23000100; static const u64 PRX_UNKNOWN = 0xFFFFFFFF8001112Eull, PRX_ALREADY_STARTED = 0xFFFFFFFF80011133ull, PRX_NOT_STARTED = 0xFFFFFFFF80011134ull, PRX_ALREADY_STOPPED = 0xFFFFFFFF80011135ull, PRX_NOT_REMOVABLE = 0xFFFFFFFF80011138ull, PRX_IS_REGISTERED = 0xFFFFFFFF80011910ull;
static struct { enum { NONE, LOADED, STARTED, STOPPED } state; std::string path; s32 check; } eula;   // `check`: the module's own state, 0 = nothing asked, -1 = failed
static u64 prx_load(u32 path) {
    if (!path) return EFAULT_; std::string name = string_at(path); std::wstring w; if (u64 r = host_path(name, false, w)) return r; if (GetFileAttributesW(w.c_str()) == INVALID_FILE_ATTRIBUTES) return ENOENT_;
    const char* last = strrchr(name.c_str(), '/'); if (_stricmp(last ? last + 1 : name.c_str(), "PsnEula.ppu.sprx")) stop("the game wants to load the module %s, which is not translated", name.c_str());
    NpLock l; if (eula.state) return PRX_IS_REGISTERED; eula = { eula.LOADED, name, 0 }; log("module %s loaded", name.c_str()); return PRX_ID;
}
LIB(sys_prx_load_module) { return prx_load(A(0)); }
LIB(sys_prx_load_module_on_memcontainer) { return prx_load(A(0)); }
LIB(sys_prx_load_module_by_fd) { stop("the game loads a module from an open file (%u), which is not written: the only module it has is loaded by its path", A(0)); }
LIB(sys_prx_load_module_on_memcontainer_by_fd) { stop("the game loads a module from an open file (%u), which is not written: the only module it has is loaded by its path", A(0)); }
LIB(sys_prx_start_module) { if (!A(3)) return EINVAL_; NpLock l; if (A(0) != PRX_ID || !eula.state) return PRX_UNKNOWN; if (eula.state != eula.LOADED) return PRX_ALREADY_STARTED; eula.state = eula.STARTED; st32(m + A(3), 0); return OK; }   // (module, arguments, data, result*, flags, options)
LIB(sys_prx_stop_module) { if (!A(3)) return EINVAL_; NpLock l; if (A(0) != PRX_ID || !eula.state) return PRX_UNKNOWN; if (eula.state != eula.STARTED) return eula.state == eula.LOADED ? PRX_NOT_STARTED : PRX_ALREADY_STOPPED; eula.state = eula.STOPPED; st32(m + A(3), 0); return OK; }
LIB(sys_prx_unload_module) { NpLock l; if (A(0) != PRX_ID || !eula.state) return PRX_UNKNOWN; if (eula.state == eula.STARTED) return PRX_NOT_REMOVABLE; eula.state = eula.NONE; return OK; }
LIB(sys_prx_get_module_list) {                                        // (flags, { size, room, count, numbers* }): the modules that the game has loaded
    u32 p = A(1); if (!p || !ld32(m + p + 16)) return EINVAL_; NpLock l; u32 n = eula.state && ld32(m + p + 8) ? 1 : 0; if (n) st32(m + ld32(m + p + 16), PRX_ID); st32(m + p + 12, n); return OK;
}
LIB(sys_prx_get_module_info) {                                        // (module, flags, { size, name[30], version[2], attributes, start, stop, segments, path*, its size, segment list*, its size })
    u32 p = A(2); if (!p || ld64(m + p) < 0x48) return EINVAL_; NpLock l; if (A(0) != PRX_ID || !eula.state) return PRX_UNKNOWN;
    memset(m + p + 8, 0, 48); strcpy(text(m, p + 8), "PsnEula"); st32(m + p + 0x44, 0);   // no entry points and no segments: the code is not in the game's memory
    if (u32 to = (u32)ld32(m + p + 0x38), room = (u32)ld32(m + p + 0x3C); to && room) snprintf(text(m, to), room, "%s", eula.path.c_str()); return OK;
}
LIB(sys_prx_exitspawn_with_level) { return OK; }                      // stops the modules before the program hands over to another; the next call ends this process
// The module's two functions. On the console it loads the agreement library, calls sceNpEulaCheckEulaStatus and is in state 1 until that has called back; an error there is state -1 at once.
static void need_eula() { if (eula.state != eula.STARTED) stop("the game calls PsnEula.ppu.sprx, which is not running"); }
LIB(nid_6A98182E) { NpLock l; need_eula(); log("the terms of use of the online game cannot be checked without a sign-in"); eula.check = -1; return ~0ull; }   // (version*, title id): starts the check
LIB(nid_E26BB117) { NpLock l; need_eula(); return (u64)(s64)eula.check; }   // (version*): how far it is
}
