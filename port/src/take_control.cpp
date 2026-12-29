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
// Controller: all the buttons of wwe2k15_take_control_buttons held, one of them just pressed (XInput
// bits; default BACK + right stick click). The words are the game's own pad object (wrestler +3112:
// +54 held, +88 just pressed), so each player moves their own wrestler. Keyboard: F7.
//
// NOT tested in game. To probe (wwe2k15_take_control_probe logs the pad words and each attempt):
// the pad words really use XInput bits; what BACK and the stick click do in a match on their own;
// camera, HUD marker and pause menu after the switch; who wins when the player moved to the other
// side; matches with a referee, managers, ladders, cages, Chamber and Rumble (eliminated wrestlers).
#include "generated/default/wwe2k15_init.h"

#include <cstdint>

#include <rex/cvar.h>
#include <rex/logging/macros.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

REXCVAR_DEFINE_BOOL(wwe2k15_take_control, false, "WWE2K15",
                    "In a match, F7 or BACK + right stick click takes control of another wrestler");
REXCVAR_DEFINE_INT32(wwe2k15_take_control_buttons, 0x00A0, "WWE2K15",
                     "Controller combination of wwe2k15_take_control (XInput button bits)");
REXCVAR_DEFINE_BOOL(wwe2k15_take_control_probe, false, "WWE2K15",
                    "Log the pad words and the attempts of wwe2k15_take_control");

REX_EXTERN(__imp__sub_82573008);  // the partner switch of one wrestler (1 when it switched)
REX_EXTERN(__imp__sub_822C3D98);  // does this match type allow a partner switch
REX_EXTERN(__imp__sub_82575768);  // is this pad action pressed (pad, action, state)

namespace {

constexpr uint32_t kWrestlers = 0x83683F00;  // nine wrestler pointers
constexpr uint32_t kSwitchAction = 38;

thread_local bool g_force_type = false;
thread_local bool g_force_action = false;

bool KeyPressed() {
  static bool was_down = false;
  DWORD pid = 0;
  GetWindowThreadProcessId(GetForegroundWindow(), &pid);
  const bool down = pid == GetCurrentProcessId() && (GetAsyncKeyState(VK_F7) & 0x8000) != 0;
  const bool pressed = down && !was_down;
  was_down = down;
  return pressed;
}

// A guest virtual call, on its own copy of the registers.
uint32_t CallMethod(PPCContext ctx, uint8_t* base, uint32_t object, uint32_t offset) {
  const uint32_t target = REX_LOAD_U32(REX_LOAD_U32(object) + offset);
  ctx.r3.u64 = object;
  REX_CALL_INDIRECT_FUNC(target);
  return ctx.r3.u32;
}

}  // namespace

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
  const uint32_t pad = self && REXCVAR_GET(wwe2k15_take_control) ? REX_LOAD_U32(self + 3112) : 0;
  if (!pad) {
    __imp__sub_82573008(ctx, base);
    return;
  }

  // Computer wrestlers go through here too: only a played one may ask.
  if (CallMethod(ctx, base, self, 128) != 0) {
    __imp__sub_82573008(ctx, base);
    return;
  }

  const uint32_t held = REX_LOAD_U16(pad + 54);
  const uint32_t fresh = REX_LOAD_U16(pad + 88);
  const uint32_t mask = uint32_t(REXCVAR_GET(wwe2k15_take_control_buttons)) & 0xFFFF;
  const bool combo = mask && (held & mask) == mask && (fresh & mask) != 0;
  const bool key = KeyPressed();
  const bool probe = REXCVAR_GET(wwe2k15_take_control_probe);
  if (probe && fresh)
    REXLOG_INFO("take control: wrestler {:08X} pad held {:04X} pressed {:04X}", self, held, fresh);
  if (!combo && !key) {
    __imp__sub_82573008(ctx, base);
    return;
  }

  uint32_t others[9] = {};
  uint32_t teams[9] = {};
  const uint32_t team = REX_LOAD_U32(self + 1496);
  for (int i = 0; i < 9; ++i) {
    others[i] = REX_LOAD_U32(kWrestlers + i * 4);
    if (!others[i] || others[i] == self) continue;
    teams[i] = REX_LOAD_U32(others[i] + 1496);
    REX_STORE_U32(others[i] + 1496, team);
  }
  g_force_type = g_force_action = true;
  __imp__sub_82573008(ctx, base);
  g_force_type = g_force_action = false;
  for (int i = 0; i < 9; ++i) {
    if (others[i] && others[i] != self) REX_STORE_U32(others[i] + 1496, teams[i]);
  }
  if (probe) REXLOG_INFO("take control: from {:08X}, switched {}", self, ctx.r3.u32);
}
