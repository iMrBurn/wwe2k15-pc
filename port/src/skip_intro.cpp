// wwe2k15 - skip the fixed waits of the boot screens (wwe2k15_skip_intro, default true)
//
// The game boots through a table of scenes (0x835B3DC0, TU4). Two of them hold the screen for a fixed time on
// top of their loading work, counted down once per frame:
//   legal screen   (scene 3, sub_8276EE28): countdown at this+120, 300 frames; it then still waits for the
//                  engine to be idle before it leaves.
//   startup screen (scene 4, sub_8276E7F0): countdown at this+128, 7 s of frames; this+132 is its own loading
//                  step (1 = resource loader, 2 = content check, 3 = done).
// Only the countdown is cut to one frame, and on the startup screen only once its loading step says "done":
// every other wait of the game stays. Found offline; see docs/PORTING_PLAN.md.
#include "generated/default/wwe2k15_init.h"

#include <rex/cvar.h>
#include <rex/logging/macros.h>

REXCVAR_DEFINE_BOOL(wwe2k15_skip_intro, true, "WWE2K15", "Skip the fixed waits of the boot screens");

REX_EXTERN(__imp__sub_8276EE28);
REX_EXTERN(__imp__sub_8276E7F0);

extern "C" REX_FUNC(sub_8276EE28) {
  const uint32_t screen = ctx.r3.u32;
  const int32_t left = static_cast<int32_t>(REX_LOAD_U32(screen + 120));
  if (REXCVAR_GET(wwe2k15_skip_intro) && left > 1) {
    REXLOG_INFO("[boot] legal screen: {} frames skipped", left - 1);
    REX_STORE_U32(screen + 120, 1);
  }
  __imp__sub_8276EE28(ctx, base);
}

extern "C" REX_FUNC(sub_8276E7F0) {
  const uint32_t screen = ctx.r3.u32;
  const int32_t left = static_cast<int32_t>(REX_LOAD_U32(screen + 128));
  if (REXCVAR_GET(wwe2k15_skip_intro) && left > 1 && REX_LOAD_U32(screen + 132) == 3) {
    REXLOG_INFO("[boot] startup screen: {} frames skipped", left - 1);
    REX_STORE_U32(screen + 128, 1);
  }
  __imp__sub_8276E7F0(ctx, base);
}
