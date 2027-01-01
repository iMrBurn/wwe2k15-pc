// wwe2k15 - take control of another wrestler already in the ring (1.0), off by default
//
// The game already hands a player's pad to a computer partner in tag matches: sub_82573008(wrestler)
// (TU4), run for every wrestler each frame. When the wrestler is played from a pad (vtable slot 32,
// offset 128, returns 0), the match type is a tag one (sub_822C3D98) and pad action 38 is pressed
// (sub_82575768), it walks the nine wrestler slots from its own index (+1236), takes the next one of
// the same team (+1496) that the computer plays, and swaps the two pads (+1232, +1488, +3796 and the
// human/computer switch, vtable offset 124).
//
// wwe2k15_take_control runs that same code for any wrestler: on our combination or key, the match
// type and action checks answer yes and every wrestler counts as a partner for the length of the
// call. The game's own partner switch is unchanged. Pressing again moves on to the next wrestler.
//
// Controller: all the buttons of wwe2k15_take_control_buttons pressed together (XInput bits; default
// BACK, as in the WWE '12 port). The game's own pad words never carry BACK, so the buttons are read at
// its XInputGetState wrapper (sub_82B89DF8). Keyboard: the keys bound to BACK (Tab, Z). No key of its
// own: F7 opens the SDK achievements overlay. With two human players, either one's press switches the
// first played wrestler (not handled yet).
//
// Tried in game (1v1 against the computer): the switch works. Not tried: tag, referee-less matches,
// ladders, cages, Chamber, Rumble, two human players.
#include "generated/default/wwe2k15_init.h"

#include <atomic>
#include <cstdint>

#include <rex/cvar.h>
#include <rex/logging/macros.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

REXCVAR_DEFINE_BOOL(wwe2k15_take_control, false, "WWE2K15",
                    "In a match, BACK (keyboard: Tab or Z) takes control of another wrestler");
REXCVAR_DEFINE_INT32(wwe2k15_take_control_buttons, 0x0020, "WWE2K15",
                     "Controller combination of wwe2k15_take_control (XInput button bits)");
REXCVAR_DEFINE_BOOL(wwe2k15_take_control_probe, false, "WWE2K15",
                    "Log the attempts of wwe2k15_take_control");

REX_EXTERN(__imp__sub_82B89DF8);  // XInputGetState(user, state)
REX_EXTERN(__imp__sub_82573008);  // the partner switch of one wrestler (1 when it switched)
REX_EXTERN(__imp__sub_822C3D98);  // does this match type allow a partner switch
REX_EXTERN(__imp__sub_82575768);  // is this pad action pressed (pad, action, state)
REX_EXTERN(__imp__sub_827407E0);  // match entry of a wrestler slot; the switch wants 0 <= byte +4 < 6

namespace {

constexpr uint32_t kWrestlers = 0x83683F00;  // nine wrestler pointers
constexpr uint32_t kSwitchAction = 38;

thread_local bool g_force_type = false;
thread_local bool g_force_action = false;
std::atomic<bool> g_pressed{false};  // the combination was just pressed, no wrestler has taken it yet

// A guest virtual call, on its own copy of the registers.
uint32_t CallMethod(PPCContext ctx, uint8_t* base, uint32_t object, uint32_t offset) {
  const uint32_t target = REX_LOAD_U32(REX_LOAD_U32(object) + offset);
  ctx.r3.u64 = object;
  REX_CALL_INDIRECT_FUNC(target);
  return ctx.r3.u32;
}

}  // namespace

extern "C" REX_FUNC(sub_82B89DF8) {
  const uint32_t user = ctx.r3.u32, state = ctx.r4.u32;
  __imp__sub_82B89DF8(ctx, base);
  if (ctx.r3.u32 != 0 || user >= 4 || !state || !REXCVAR_GET(wwe2k15_take_control)) return;
  static std::atomic<uint16_t> last[4];
  const uint16_t buttons = REX_LOAD_U16(state + 4);
  const uint16_t mask = uint16_t(REXCVAR_GET(wwe2k15_take_control_buttons));
  const uint16_t before = last[user].exchange(buttons);
  if (mask && (buttons & mask) == mask && (before & mask) != mask) g_pressed = true;
}

extern "C" REX_FUNC(sub_822C3D98) {
  if (g_force_type) {
    g_force_type = false;
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_822C3D98(ctx, base);
}

extern "C" REX_FUNC(sub_82575768) {
  if (g_force_action && ctx.r4.u32 == kSwitchAction) {
    g_force_action = false;
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_82575768(ctx, base);
}

extern "C" REX_FUNC(sub_82573008) {
  const uint32_t self = ctx.r3.u32;
  // Computer wrestlers go through here too: only a played one may take the press.
  if (!self || !g_pressed || !REXCVAR_GET(wwe2k15_take_control) || !REX_LOAD_U32(self + 3112) ||
      CallMethod(ctx, base, self, 128) != 0 || !g_pressed.exchange(false)) {
    __imp__sub_82573008(ctx, base);
    return;
  }

  const bool probe = REXCVAR_GET(wwe2k15_take_control_probe);
  // Only wrestlers (byte +1036 == 0) are candidates: they get our team, and their match entry is made
  // acceptable for the length of the call.
  uint32_t others[9] = {}, teams[9] = {}, entries[9] = {};
  uint8_t marks[9] = {};
  const uint32_t team = REX_LOAD_U32(self + 1496);
  for (int i = 0; i < 9; ++i) {
    const uint32_t other = REX_LOAD_U32(kWrestlers + i * 4);
    if (!other || other == self || REX_LOAD_U8(other + 1036) != 0) continue;
    others[i] = other;
    teams[i] = REX_LOAD_U32(other + 1496);
    REX_STORE_U32(other + 1496, team);
    PPCContext call = ctx;
    call.r3.u64 = i;
    __imp__sub_827407E0(call, base);
    entries[i] = call.r3.u32;
    if (!entries[i]) continue;
    marks[i] = REX_LOAD_U8(entries[i] + 4);
    if (probe) REXLOG_INFO("take control: slot {} {:08X} entry byte {}", i, other, marks[i]);
    if (marks[i] >= 6) REX_STORE_U8(entries[i] + 4, 0);
  }
  g_force_type = g_force_action = true;
  __imp__sub_82573008(ctx, base);
  g_force_type = g_force_action = false;
  for (int i = 0; i < 9; ++i) {
    if (!others[i]) continue;
    REX_STORE_U32(others[i] + 1496, teams[i]);
    if (entries[i]) REX_STORE_U8(entries[i] + 4, marks[i]);
  }
  if (probe) REXLOG_INFO("take control: from {:08X}, switched {}", self, ctx.r3.u32);
}
