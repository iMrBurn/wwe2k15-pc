// wwe2k15 - native half-float pack (wwe2k15_fast_half_pack, default false)
//
// sub_82B0F440(r3 = out, f1, f2) packs two floats into two halves; the CPU skinning loops call it once per
// vertex (about 3.6 % of busy samples on native, 2026-10-30). The recompiled version converts four vector
// lanes through the stack; this one converts the two that are used.
//
// One difference, on purpose: the recompiled code loses the sign of the FIRST value (rexglue's vpkd3d128
// reads the sign back from the source register after having written over it, when both are v63). Here the
// sign is kept, as on the console. See docs/PORTING_PLAN.md, 2026-12-29.
//
// Not reproduced: the scratch words below the guest stack pointer (dead once this leaf returns) and v63
// (volatile). The MXCSR mode is left alone: a float denormal gives a zero half either way.
#include "generated/default/wwe2k15_init.h"

#include <bit>

#include <rex/cvar.h>

#include "half_pack.h"

REXCVAR_DEFINE_BOOL(wwe2k15_fast_half_pack, false, "WWE2K15",
                    "Native float-to-half pack in CPU skinning (also keeps the sign the recompiled code drops)");

REX_EXTERN(__imp__sub_82B0F440);

extern "C" REX_FUNC(sub_82B0F440) {
  if (!REXCVAR_GET(wwe2k15_fast_half_pack)) {
    __imp__sub_82B0F440(ctx, base);
    return;
  }
  const uint16_t first = Wwe2k15FloatBitsToHalf(std::bit_cast<uint32_t>(static_cast<float>(ctx.f1.f64)));
  const uint16_t second = Wwe2k15FloatBitsToHalf(std::bit_cast<uint32_t>(static_cast<float>(ctx.f2.f64)));
  ctx.r8.u64 = second;
  ctx.r9.u64 = first;
  ctx.r10.s64 = ctx.r11.s64 = ctx.r1.s64 - 16;
  REX_STORE_U16(ctx.r3.u32 + 0, first);
  REX_STORE_U16(ctx.r3.u32 + 2, second);
}
