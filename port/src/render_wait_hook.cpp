// wwe2k15 - render thread ring-wait hook
//
// sub_82BB0180 (base: sub_82BA8208) is the title's D3D command-ring wait: it calls sub_82BAC6B0
// (base: sub_82BA4738) in a loop
// until the GPU's ring read pointer passes a target. On the console that poll burns
// cycles with `db16cyc` delay instructions; here those are no-ops, so the render thread
// spins a whole core at ~90 % while it waits for the host command processor. This hook
// keeps the original function (and its timeout / hang handling) and only adds a short
// spin followed by short sleeps while the wait continues.

#include "generated/default/wwe2k15_init.h"

#include <rex/cvar.h>
#include <rex/logging/macros.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#include <intrin.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>

#include <fmt/format.h>

// On by default since the 2026-10-26 A/B run: same pacing (60 fps in match, 30 in entrances), the
// render thread drops from ~92 % of a core to ~1 % and the whole game from 200 % to 115 %.
REXCVAR_DEFINE_BOOL(wwe2k15_render_wait_yield, true, "WWE2K15",
                    "Let the render thread sleep briefly while waiting for the GPU ring");

REX_EXTERN(__imp__sub_82BAC6B0);

namespace {

constexpr double kSpinUs = 150.0;    // keep the latency of short waits unchanged
constexpr double kSleepUs = 250.0;   // then wait in small slices
constexpr double kNewWaitGapUs = 2000.0;

struct WaitState {
  uint64_t qpc_freq = 0;
  uint64_t last_call = 0;
  uint64_t wait_start = 0;
  void* timer = nullptr;
};

thread_local WaitState state;

void SleepSlice(WaitState& s) {
#if defined(_WIN32)
  if (!s.timer) {
    s.timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                     TIMER_ALL_ACCESS);
  }
  if (s.timer) {
    LARGE_INTEGER due;
    due.QuadPart = -static_cast<LONGLONG>(kSleepUs * 10.0);  // 100 ns units, relative
    if (SetWaitableTimer(s.timer, &due, 0, nullptr, nullptr, FALSE)) {
      WaitForSingleObject(s.timer, 5);
      return;
    }
  }
  SwitchToThread();
#endif
}

}  // namespace

// Microseconds the render thread spent waiting for the GPU ring (diagnostics, read by
// framerate_hook.cpp).
std::atomic<uint64_t> g_wwe2k15_gpu_wait_us{0};

namespace {
thread_local bool t_in_wait = false;
thread_local uint64_t t_wait_begin = 0;
uint64_t QpcUs() {
  LARGE_INTEGER f, c;
  QueryPerformanceFrequency(&f);
  QueryPerformanceCounter(&c);
  return static_cast<uint64_t>(c.QuadPart * 1000000.0 / f.QuadPart);
}
}  // namespace

extern "C" REX_FUNC(sub_82BAC6B0) {
  __imp__sub_82BAC6B0(ctx, base);
  if (ctx.r3.u32 == 1 && !t_in_wait) {
    t_in_wait = true;
    t_wait_begin = QpcUs();
  } else if (ctx.r3.u32 != 1 && t_in_wait) {
    t_in_wait = false;
    g_wwe2k15_gpu_wait_us.fetch_add(QpcUs() - t_wait_begin, std::memory_order_relaxed);
  }
  // r3 == 1: the poll says the GPU has not caught up yet, so the caller will call again.
  if (ctx.r3.u32 != 1 || !REXCVAR_GET(wwe2k15_render_wait_yield)) {
    return;
  }
#if defined(_WIN32)
  WaitState& s = state;
  if (!s.qpc_freq) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    s.qpc_freq = static_cast<uint64_t>(f.QuadPart);
  }
  LARGE_INTEGER now_li;
  QueryPerformanceCounter(&now_li);
  const uint64_t now = static_cast<uint64_t>(now_li.QuadPart);
  const double us_per_tick = 1e6 / static_cast<double>(s.qpc_freq);
  if ((now - s.last_call) * us_per_tick > kNewWaitGapUs) {
    s.wait_start = now;  // a new wait began; the previous one ended
  }
  s.last_call = now;
  if ((now - s.wait_start) * us_per_tick > kSpinUs) {
    SleepSlice(s);
  } else {
    _mm_pause();
  }
#endif
}

// Issue #33: Create a Championship froze (analysis: docs/PORTING_PLAN.md, 2026-12-27).
//
// The title has its own lock for the D3D device: sub_82AA22E8 enters the critical section at
// [0x838D85D8]+176 (and takes the device's thread ownership), sub_82AA2330 leaves it. The render
// loop sub_82AB05D8 holds it while it draws and lets go of it only around its wait for the job
// threads. Most loading code takes it before it touches a texture; the logo loading of the
// championship editor does not. Its calls to the D3D helper sub_82BA8358 wait for a fence, which can
// close the ring segment while the render thread writes: the segment's trailer with the fences is
// overwritten and the game waits for ever.
//
// wwe2k15_d3d_ring_lock: a helper call takes that same critical section (recursive, so a caller that
// already has it goes straight on). Only the critical section, not the device's ownership: the
// helper then keeps using the path the title has for threads that do not own the device. The wait is
// bounded (kHelperWaitMs), then the call goes on as the original game would, and it is logged.
//
// It replaces the handshake of 0.3.5 to 0.6.x, which guessed the render thread's safe points: its
// nested-wait count never came back to zero, so it protected almost nothing, and repaired it
// made helpers that held the title's lock wait for a render thread that was waiting for that lock.
REXCVAR_DEFINE_BOOL(wwe2k15_d3d_ring_lock, true, "WWE2K15",
                    "Take the game's own D3D device lock around texture helper calls that forgot it "
                    "(Create a Championship freeze, issue #33). To turn it off: "
                    "wwe2k15_d3d_ring_lock = false in wwe2k15.toml");

REX_EXTERN(__imp__sub_82BA8358);
REX_EXTERN(__imp__sub_82AA2330);
REX_EXTERN(__imp__RtlTryEnterCriticalSection);
REX_EXTERN(__imp__RtlLeaveCriticalSection);

namespace {
constexpr uint32_t kDeviceHolder = 0x838D85D8;  // -> object: +132 D3D device, +176 critical section
constexpr int kHelperWaitMs = 100;
constexpr int kHandOverMs = 5;
constexpr int kHelperQuietUs = 500;  // no helper for this long: the render thread goes on
std::atomic<uint32_t> g_render_thread{0};    // the thread that presents
std::atomic<uint32_t> g_helpers_waiting{0};  // helper calls waiting for the device lock
std::atomic<uint32_t> g_helper_calls{0}, g_helper_waited{0}, g_helper_timeouts{0};
std::atomic<uint32_t> g_helper_worst_us{0};
std::atomic<uint64_t> g_helper_wait_us{0};   // total time waited
std::atomic<uint64_t> g_helper_last_us{0};   // when a helper last held the lock

uint32_t ThisThread() { return static_cast<uint32_t>(GetCurrentThreadId()); }

// Guest kernel calls on a copy of the registers: the caller's stay untouched.
bool TryEnterDeviceLock(const PPCContext& ctx, uint8_t* base, uint32_t cs) {
  PPCContext c = ctx;
  c.r3.u64 = cs;
  __imp__RtlTryEnterCriticalSection(c, base);
  return c.r3.u32 != 0;
}
void LeaveDeviceLock(const PPCContext& ctx, uint8_t* base, uint32_t cs) {
  PPCContext c = ctx;
  c.r3.u64 = cs;
  __imp__RtlLeaveCriticalSection(c, base);
}
}  // namespace

// framerate_hook.cpp, once per guest present, on the render thread.
void Wwe2k15RingLockOnPresent() {
  const uint32_t me = ThisThread();
  if (g_render_thread.load(std::memory_order_relaxed) != me) {
    g_render_thread.store(me, std::memory_order_relaxed);
    REXLOG_INFO("D3D ring lock: render thread {}", me);
  }
}

extern "C" REX_FUNC(sub_82BA8358) {
  const uint32_t holder = REXCVAR_GET(wwe2k15_d3d_ring_lock) ? REX_LOAD_U32(kDeviceHolder) : 0;
  if (!holder || g_render_thread.load(std::memory_order_relaxed) == ThisThread()) {
    __imp__sub_82BA8358(ctx, base);
    return;
  }
  const uint32_t cs = holder + 176;
  const uint32_t calls = g_helper_calls.fetch_add(1, std::memory_order_relaxed) + 1;
  bool locked = TryEnterDeviceLock(ctx, base, cs);
  if (!locked) {
    g_helpers_waiting.fetch_add(1);
    const uint64_t start = QpcUs();
    uint64_t waited = 0;
    while (!(locked = TryEnterDeviceLock(ctx, base, cs))) {
      waited = QpcUs() - start;
      if (waited > uint64_t(kHelperWaitMs) * 1000)
        break;
      if (waited < 200)
        _mm_pause();
      else
        SwitchToThread();
    }
    g_helper_last_us.store(QpcUs());
    g_helpers_waiting.fetch_sub(1);
    g_helper_waited.fetch_add(1, std::memory_order_relaxed);
    g_helper_wait_us.fetch_add(QpcUs() - start, std::memory_order_relaxed);
    uint32_t worst = g_helper_worst_us.load(std::memory_order_relaxed);
    while (waited > worst &&
           !g_helper_worst_us.compare_exchange_weak(worst, static_cast<uint32_t>(waited))) {
    }
    if (!locked) {
      const uint32_t n = g_helper_timeouts.fetch_add(1, std::memory_order_relaxed);
      if (n < 16 || (n & 255) == 0)
        REXLOG_WARN("D3D ring lock: helper went on without the device lock after {} ms ({} of {} "
                    "calls, owner thread {:08X}, caller {:08X})",
                    kHelperWaitMs, n + 1, calls, REX_LOAD_U32(holder + 140),
                    static_cast<uint32_t>(ctx.lr));
    }
  }
  __imp__sub_82BA8358(ctx, base);
  if (locked) {
    g_helper_last_us.store(QpcUs());
    LeaveDeviceLock(ctx, base, cs);
  }
  if ((calls & 1023) == 0)
    REXLOG_INFO("D3D ring lock: {} helper calls, {} waited (worst {:.1f} ms, total {} ms), {} without the "
                "lock",
                calls, g_helper_waited.load(std::memory_order_relaxed),
                g_helper_worst_us.load(std::memory_order_relaxed) / 1000.0,
                g_helper_wait_us.load(std::memory_order_relaxed) / 1000,
                g_helper_timeouts.load(std::memory_order_relaxed));
}

// The title's "release the device". The render loop may take it back within microseconds, too
// fast for a waiting helper. Loading makes hundreds of helper calls in a row: one per frame cost
// about 10 s before a match, so stay out until they pause (kHelperQuietUs), at most kHandOverMs.
extern "C" REX_FUNC(sub_82AA2330) {
  __imp__sub_82AA2330(ctx, base);
  if (!g_helpers_waiting.load() ||
      g_render_thread.load(std::memory_order_relaxed) != ThisThread())
    return;
  const uint64_t start = QpcUs();
  for (uint64_t now = start; now - start < uint64_t(kHandOverMs) * 1000; now = QpcUs()) {
    const uint64_t last = g_helper_last_us.load();
    if (!g_helpers_waiting.load() && now > last && now - last > uint64_t(kHelperQuietUs))
      break;
    SwitchToThread();
  }
}
