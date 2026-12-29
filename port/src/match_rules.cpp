// wwe2k15 - free match rules, same superstar twice, women's matches, arena select in the Royal Rumble
// (1.0), all off by default
//
// Match Creator (opened from the match-up screen) keeps two option screens, MatchCreator_Rules
// (10 rows) and MatchCreator_WinCondition (11 rows). Each holds its rows at this+48 / this+52, 28
// bytes per row: +4 current value, +8 value on entry, +12 permission, +20 lock. A row is greyed when
// its lock is set or its permission is 0, 2 or 7 (rules; 4 too on the ELIMINATION row, and 4 cannot
// be selected), 0, 1 or 2 (win condition): sub_82A0C040 / sub_82A0C0F8 and sub_82A0CF58 /
// sub_82A0D150 (TU4). wwe2k15_free_match_rules gives the rows of the two masks permission 50 and no
// lock before the game reads them, so the player chooses.
// The row names are those of WWE '12, which has the same two pages with the same row counts
// (docs/match_creator.md of wwe12-pc); they still have to be checked on screen:
//   rules: 0 DQ, 1 ROPE BREAK, 2 RING OUT, 3 ELIMINATION, 4 FALLS COUNT ANYWHERE, 5 TIME LIMIT,
//          6-9 weapon slots
//   win:   0 PIN AND GIVE UP, 1 2 OUT OF 3 FALLS, 2 IRONMAN, 3 OVER THE TOP ROPE, 4 K.O.,
//          5 LAST MAN STANDING, 6 FINISHER, 7 FIRST BLOOD, 8 FLAMING TABLE, 9 CLIMB OUT OF CAGE,
//          10 ESCAPE THROUGH DOOR
// The default masks open the rows the user chose in WWE '12 (time limit, elimination, over the top
// rope, K.O., last man standing). The match type is not checked yet: opening them in any match type
// may give a match that cannot end or crashes.
//
// wwe2k15_rumble_arena_select: the match-up screen allows "Arena" only when its word +3824 is set;
// sub_82A02680 clears it for match category 5 (Royal Rumble). The hook sets it again.
//
// wwe2k15_same_superstar_twice: the character select asks sub_828957B8 which slot already has the
// hovered superstar and refuses it when that slot has confirmed (sub_827C0660, sub_827C0990,
// sub_827C6FE0, sub_827C85C0). For those four callers only, the answer becomes "no slot" (-1); the
// other callers look up a slot for their own bookkeeping. The list may still draw the name greyed,
// and two copies of one superstar in a match are untested (they would share model and name).
// The pick is then validated by sub_82897570(match, slot) (2 = allowed, 1 = refused), which refuses a
// superstar another slot holds (slot entries of 156 bytes; Royal Rumble: a picked list). When it
// refuses, it is asked again with those copies hidden; the random fill keeps the game's answer.
//
// wwe2k15_womens_matches: the same function refuses women in the match types whose gender code says
// so. Its sex lookup (sub_822C84F0, one call) is answered so that the first slot chooses: a woman
// there makes a women's match (women accepted, men refused), a man leaves the game's rule. The Royal
// Rumble builds its list of allowed entrants elsewhere: not covered.
//
// wwe2k15_match_rules_probe: logs the rows of the two screens as the game reads them.
#include "generated/default/wwe2k15_init.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/logging/macros.h>

REXCVAR_DEFINE_BOOL(wwe2k15_free_match_rules, false, "WWE2K15",
                    "Match Creator: rules and win conditions fixed by the match type become the player's choice");
REXCVAR_DEFINE_INT32(wwe2k15_free_rules_mask, 0x28, "WWE2K15",
                     "Rows of the Match Creator rules page opened by wwe2k15_free_match_rules (bit = row)");
REXCVAR_DEFINE_INT32(wwe2k15_free_win_mask, 0x38, "WWE2K15",
                     "Rows of the Match Creator win condition page opened by wwe2k15_free_match_rules");
REXCVAR_DEFINE_BOOL(wwe2k15_rumble_arena_select, false, "WWE2K15", "Royal Rumble: the arena can be chosen");
REXCVAR_DEFINE_BOOL(wwe2k15_same_superstar_twice, false, "WWE2K15",
                    "Character select: a superstar already taken can be picked again");
REXCVAR_DEFINE_BOOL(wwe2k15_womens_matches, false, "WWE2K15",
                    "Match types closed to women accept them when the first superstar picked is a woman");
REXCVAR_DEFINE_BOOL(wwe2k15_match_rules_probe, false, "WWE2K15",
                    "Log the rows of the match rules / win condition screens");

REX_EXTERN(__imp__sub_82A0C040);  // rules page: grey state of the rows
REX_EXTERN(__imp__sub_82A0C0F8);  // rules page: which rows can be selected
REX_EXTERN(__imp__sub_82A0CF58);  // win condition page: grey state
REX_EXTERN(__imp__sub_82A0D150);  // win condition page: selection
REX_EXTERN(__imp__sub_82A02680);  // match-up screen: sets the arena select word

REX_EXTERN(__imp__sub_828957B8);  // which match slot has this superstar, -1 if none
REX_EXTERN(__imp__sub_82897570);  // may this slot keep its superstar (2 yes, 1 no, 0 no slot)
REX_EXTERN(__imp__sub_822C84F0);  // a superstar's sex: 0 man, 1 woman, 2 unknown

namespace {

constexpr uint32_t kRowBytes = 28, kPermission = 12, kLock = 20, kPlayerChooses = 50;
constexpr uint32_t kRulesRows = 48, kRulesCount = 10;
constexpr uint32_t kWinRows = 52, kWinCount = 11;

uint32_t Ld32(const uint8_t* base, uint32_t addr) {
  uint32_t v;
  std::memcpy(&v, base + addr, 4);
  return __builtin_bswap32(v);
}

void St32(uint8_t* base, uint32_t addr, uint32_t v) {
  v = __builtin_bswap32(v);
  std::memcpy(base + addr, &v, 4);
}

void Rows(uint8_t* base, const char* page, uint32_t rows, uint32_t count, uint32_t mask) {
  if (REXCVAR_GET(wwe2k15_match_rules_probe)) {
    std::string line;
    for (uint32_t i = 0; i < count; ++i) {
      const uint32_t row = rows + i * kRowBytes;
      line += fmt::format(" [{}: value {} permission {} lock {}]", i, Ld32(base, row + 4),
                          Ld32(base, row + kPermission), Ld32(base, row + kLock));
    }
    REXLOG_INFO("[rules] {} page {:08X}:{}", page, rows, line);
  }
  if (!REXCVAR_GET(wwe2k15_free_match_rules)) return;
  for (uint32_t i = 0; i < count; ++i) {
    if (!(mask & (1u << i))) continue;
    const uint32_t row = rows + i * kRowBytes;
    St32(base, row + kPermission, kPlayerChooses);
    St32(base, row + kLock, 0);
  }
}

// Return addresses of the four "is it taken?" calls of the character select.
constexpr uint32_t kTakenCalls[] = {0x827C070C, 0x827C0A44, 0x827C7094, 0x827C86E8};
// Return addresses of the random fill's calls of sub_82897570 (sub_827BF7D0, sub_827C0F60).
constexpr uint32_t kRandomCalls[] = {0x827BFC18, 0x827BFCE0, 0x827BFD70, 0x827C1314};
// Return address of sub_82897570's "is this a woman?" call of sub_822C84F0.
constexpr uint32_t kWomanCheck = 0x82897894;

constexpr uint32_t kRefused = 1, kNoSuperstar = 500;
constexpr uint32_t kSlotSet = 11000, kSlotSetBytes = 1100, kSlots = 156, kSlotBytes = 156, kSlotCount = 6;
constexpr uint32_t kRumbleList = 11216, kRumbleCount = 11936, kRumbleMax = 40;

// Sets every other holder of the superstar in `slot` to "nobody" and returns what to put back.
std::vector<uint32_t> HideCopies(uint8_t* base, uint32_t match, uint32_t slot) {
  std::vector<uint32_t> hidden;
  const uint32_t slots = match + Ld32(base, match + kSlotSet) * kSlotSetBytes + kSlots;
  const uint32_t id = Ld32(base, slots + slot * kSlotBytes);
  if (id >= kNoSuperstar) return hidden;
  const auto hide = [&](uint32_t at) {
    if (Ld32(base, at) != id) return;
    hidden.push_back(at);
    St32(base, at, kNoSuperstar);
  };
  for (uint32_t i = 0; i < kSlotCount; ++i)
    if (i != slot) hide(slots + i * kSlotBytes);
  const uint32_t picked = Ld32(base, match + kRumbleCount);
  for (uint32_t i = 0; i < picked && i < kRumbleMax; ++i) hide(match + kRumbleList + i * 4);
  return hidden;
}

uint32_t Sex(PPCContext& ctx, uint8_t* base, uint32_t superstar) {
  PPCContext call = ctx;
  call.r3.u64 = superstar;
  __imp__sub_822C84F0(call, base);
  return call.r3.u32;
}

}  // namespace

extern "C" REX_FUNC(sub_828957B8) {
  if (REXCVAR_GET(wwe2k15_same_superstar_twice)) {
    for (const uint32_t caller : kTakenCalls) {
      if (static_cast<uint32_t>(ctx.lr) == caller) {
        ctx.r3.s64 = -1;
        return;
      }
    }
  }
  __imp__sub_828957B8(ctx, base);
}

extern "C" REX_FUNC(sub_82897570) {
  const PPCContext before = ctx;
  __imp__sub_82897570(ctx, base);
  if (ctx.r3.u32 != kRefused || !REXCVAR_GET(wwe2k15_same_superstar_twice)) return;
  for (const uint32_t caller : kRandomCalls)
    if (static_cast<uint32_t>(before.lr) == caller) return;
  const uint32_t match = before.r3.u32, slot = before.r4.u32;
  if (match < 0x10000 || slot >= kSlotCount) return;
  const std::vector<uint32_t> hidden = HideCopies(base, match, slot);
  if (hidden.empty()) return;
  const uint32_t id = Ld32(base, match + Ld32(base, match + kSlotSet) * kSlotSetBytes + kSlots + slot * kSlotBytes);
  PPCContext again = before;
  __imp__sub_82897570(again, base);
  for (const uint32_t at : hidden) St32(base, at, id);
  ctx.r3.u64 = again.r3.u64;
}

// At kWomanCheck (inside sub_82897570): r24 = the slot being checked, r28 = the first slot.
extern "C" REX_FUNC(sub_822C84F0) {
  if (static_cast<uint32_t>(ctx.lr) != kWomanCheck || !REXCVAR_GET(wwe2k15_womens_matches)) {
    __imp__sub_822C84F0(ctx, base);
    return;
  }
  const uint32_t slot = ctx.r24.u32, first_slot = ctx.r28.u32;
  const uint32_t sex = Sex(ctx, base, ctx.r3.u32);
  uint32_t answer = sex;
  if (slot == 0) {
    answer = 0;
  } else {
    const uint32_t first = Ld32(base, first_slot);
    if (first < kNoSuperstar && Sex(ctx, base, first) == 1) answer = sex == 1 ? 0 : 1;
  }
  ctx.r3.u64 = answer;
}

#define ROWS_HOOK(function, page, first, count, mask)                                    \
  extern "C" REX_FUNC(function) {                                                        \
    const uint32_t screen = ctx.r3.u32;                                                  \
    if (screen >= 0x10000)                                                               \
      Rows(base, page, screen + first, count, static_cast<uint32_t>(REXCVAR_GET(mask))); \
    __imp__##function(ctx, base);                                                        \
  }

ROWS_HOOK(sub_82A0C040, "rules", kRulesRows, kRulesCount, wwe2k15_free_rules_mask)
ROWS_HOOK(sub_82A0C0F8, "rules", kRulesRows, kRulesCount, wwe2k15_free_rules_mask)
ROWS_HOOK(sub_82A0CF58, "win condition", kWinRows, kWinCount, wwe2k15_free_win_mask)
ROWS_HOOK(sub_82A0D150, "win condition", kWinRows, kWinCount, wwe2k15_free_win_mask)

extern "C" REX_FUNC(sub_82A02680) {
  const uint32_t screen = ctx.r3.u32;
  __imp__sub_82A02680(ctx, base);
  if (screen >= 0x10000 && REXCVAR_GET(wwe2k15_rumble_arena_select)) St32(base, screen + 3824, 1);
}
