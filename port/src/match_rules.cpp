// wwe2k15 - probe for the match rules screens (1.0: free match rules), diagnostic only
//
// The game keeps two screen classes named MatchCreator_WinCondition and MatchCreator_Rules (screen
// factory sub_82A09030, TU4). With wwe2k15_match_rules_probe on, their construction and their setup
// method are logged with the object's words, to learn whether 2K15 reaches them, from which match
// types, and which fields hold the rows' allowed / current values (WWE '12's equivalent reads them
// from per-match-type tables: docs/match_creator.md of wwe12-pc). Nothing is changed.
#include "generated/default/wwe2k15_init.h"

#include <cstdint>
#include <cstring>
#include <string>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/logging/macros.h>

REXCVAR_DEFINE_BOOL(wwe2k15_match_rules_probe, false, "WWE2K15",
                    "Log the match rules / win condition screens when the game builds them");

REX_EXTERN(__imp__sub_82A0BAC8);  // Rules screen constructor (376 bytes, vtable 82057158)
REX_EXTERN(__imp__sub_82A0BDD0);  // its setup method (vtable +32)
REX_EXTERN(__imp__sub_82A0CC40);  // Win condition screen constructor (408 bytes, vtable 820571E0)
REX_EXTERN(__imp__sub_82A0CD58);  // its setup method (vtable +32)

namespace {

uint32_t Ld32(const uint8_t* base, uint32_t addr) {
  uint32_t v;
  std::memcpy(&v, base + addr, 4);
  return __builtin_bswap32(v);
}

void Dump(const uint8_t* base, const char* what, uint32_t obj, uint32_t size) {
  if (obj < 0x10000) return;
  REXLOG_INFO("[rules] {} {:08X}:", what, obj);
  for (uint32_t row = 0; row < size; row += 32) {
    std::string line;
    for (uint32_t o = row; o < row + 32 && o < size; o += 4)
      line += fmt::format(" {:08X}", Ld32(base, obj + o));
    REXLOG_INFO("[rules]   +{:03}:{}", row, line);
  }
}

}  // namespace

#define RULES_PROBE(function, what, size)                                  \
  extern "C" REX_FUNC(function) {                                          \
    const uint32_t obj = ctx.r3.u32;                                       \
    __imp__##function(ctx, base);                                          \
    if (REXCVAR_GET(wwe2k15_match_rules_probe)) Dump(base, what, obj, size); \
  }

RULES_PROBE(sub_82A0BAC8, "rules screen built", 376)
RULES_PROBE(sub_82A0BDD0, "rules screen set up", 376)
RULES_PROBE(sub_82A0CC40, "win condition screen built", 408)
RULES_PROBE(sub_82A0CD58, "win condition screen set up", 408)
