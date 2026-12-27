// wwe2k15 - USER PLAYLIST in the entrance music list
//
// The player's songs (the "music" folder next to the exe, served as the console's playlists by the SDK patch
// rexglue-sdk-xmp-music.patch) are enumerated by the game, and its code handles entrance music id 9998 as
// "user playlist", but the entrance music list it loads from its data has no such line. When a music screen opens
// and at least one playlist exists, the line is added after NONE.
//
// TU4: sub_834095D0 (music list of Create an Entrance) and sub_833FABC8 (the other screen that looks for 9998)
// take r4 -> { .., list at +4 }. A list is { count at +0, items at +8 }, an item 24 bytes: id, flags, sound event,
// name (string pointer), name length (0 = not owned), 0x36. sub_83254318(music manager) answers "are there
// playlists?".
//
// The items are a new[] array of the game's heap (element count at items - 4): sub_82270840, the list's destructor,
// walks that count and frees the array. The longer copy made here is not one, so the game's own array is put back
// before the destructor runs (without this the game looped for ever when leaving the editor).
#include "generated/default/wwe2k15_init.h"

#include <cstdint>
#include <cstring>
#include <mutex>
#include <unordered_map>

#include <rex/logging/macros.h>
#include <rex/system/kernel_state.h>

REX_EXTERN(__imp__sub_834095D0);
REX_EXTERN(__imp__sub_833FABC8);
REX_EXTERN(__imp__sub_83254318);
REX_EXTERN(__imp__sub_82270840);

namespace {

constexpr uint32_t kMusicManagerPtr = 0x8396E4C8;
constexpr uint32_t kNoneId = 9999, kUserPlaylistId = 9998, kItemBytes = 24;
constexpr char kName[] = "USER PLAYLIST";

uint32_t Ld32(const uint8_t* base, uint32_t a) {
  uint32_t v;
  std::memcpy(&v, base + a, 4);
  return __builtin_bswap32(v);
}

void St32(uint8_t* base, uint32_t a, uint32_t v) {
  v = __builtin_bswap32(v);
  std::memcpy(base + a, &v, 4);
}

struct Swapped {
  uint32_t items, count, copy;  // the game's array and count, and our copy now in the list
};
std::mutex g_mutex;
std::unordered_map<uint32_t, Swapped> g_swapped;  // by list address

void RestoreList(uint8_t* base, uint32_t list) {
  std::lock_guard lock(g_mutex);
  const auto it = g_swapped.find(list);
  if (it == g_swapped.end())
    return;
  if (Ld32(base, list + 8) == it->second.copy) {
    St32(base, list + 8, it->second.items);
    St32(base, list, it->second.count);
  }
  REX_KERNEL_MEMORY()->SystemHeapFree(it->second.copy);
  g_swapped.erase(it);
}

void AddUserPlaylistLine(const PPCContext& ctx, uint8_t* base) {
  const uint32_t args = ctx.r4.u32;
  const uint32_t list = args ? Ld32(base, args + 4) : 0;
  const uint32_t manager = Ld32(base, kMusicManagerPtr);
  if (!list || !manager)
    return;
  const uint32_t count = Ld32(base, list), items = Ld32(base, list + 8);
  if (count == 0 || count > 1000 || !items || Ld32(base, items) != kNoneId)
    return;
  for (uint32_t i = 1; i < count; ++i)
    if (Ld32(base, items + i * kItemBytes) == kUserPlaylistId)
      return;
  PPCContext c = ctx;
  c.r3.u64 = manager;
  __imp__sub_83254318(c, base);
  if (!c.r3.u32)
    return;
  const uint32_t bytes = (count + 1) * kItemBytes;
  const uint32_t block = REX_KERNEL_MEMORY()->SystemHeapAlloc(bytes + sizeof(kName));
  if (!block)
    return;
  std::memcpy(base + block, base + items, kItemBytes);
  std::memcpy(base + block + 2 * kItemBytes, base + items + kItemBytes, (count - 1) * kItemBytes);
  const uint32_t line = block + kItemBytes;
  std::memcpy(base + line, base + items, kItemBytes);  // NONE's line: no flags, no sound event
  St32(base, line, kUserPlaylistId);
  St32(base, line + 12, block + bytes);
  std::memcpy(base + block + bytes, kName, sizeof(kName));
  St32(base, list + 8, block);
  St32(base, list, count + 1);
  {
    std::lock_guard lock(g_mutex);
    g_swapped[list] = {items, count, block};
  }
  REXLOG_INFO("custom music: USER PLAYLIST added to the entrance music list ({} lines)", count + 1);
}

}  // namespace

extern "C" REX_FUNC(sub_834095D0) {
  AddUserPlaylistLine(ctx, base);
  __imp__sub_834095D0(ctx, base);
}

extern "C" REX_FUNC(sub_833FABC8) {
  AddUserPlaylistLine(ctx, base);
  __imp__sub_833FABC8(ctx, base);
}

extern "C" REX_FUNC(sub_82270840) {
  RestoreList(base, ctx.r3.u32);
  __imp__sub_82270840(ctx, base);
}
