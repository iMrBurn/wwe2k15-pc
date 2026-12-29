// WWE 2K15 on screens that are not 16:9 (wwe2k15_widescreen, svr_resources.cpp): the camera side.
//
// The game's cameras take their aspect ratio from one 16:9 constant (0x820263A0; 4:3 at 0x82003D14
// for standard-definition consoles), read by six functions:
// - sub_82AAE060, a camera's projection (vertical field of view at camera+512, near +500, far +504),
//   through sub_82AAD7D8 (field of view, aspect, near, far);
// - sub_827527C0 (most likely culling), sub_82757148, sub_827574B0 and sub_82756B90 (most likely the
//   shadow fit), which hand it to sub_82B45118 (near, far, field of view, aspect: a view volume);
// - sub_826C6AC8, a view volume of the current camera up to a given distance, built on its own.
// While a 3D scene is drawn in another shape (SvrSceneShape), the constant holds that shape: a wider
// view on a wider screen. Narrower than 16:9 (16:10), the vertical field of view is widened as
// well, so the view keeps 16:9's width and shows more above and below.
//
// The view volumes take the half width as tan(half angle * aspect), a little wider than the
// projection's tan(half angle) * aspect at 16:9. That grows much faster than the picture on wider
// screens and turns negative past 90 degrees (32:9 with a 51 degree view): sub_82B45118 gets the
// aspect that gives the 16:9 volume's width times the screen's widening instead.
//
// Adapted from WWE '12 PC (wwe12_widescreen.cpp), itself adapted from Kaiko's SvR 2011 port
// (native_widescreen), with Kaiko's permission (THIRD_PARTY.md).

#include <atomic>
#include <cmath>

#include <rex/cvar.h>
#include <rex/system/xmemory.h>

#include "core/logging.h"
#include "core/memory_helpers.h"
#include "svr_hook.h"
#include "svr_resources.h"

REX_EXTERN(__imp__sub_82AAD7D8);
REX_EXTERN(__imp__sub_82B45118);
REX_EXTERN(__imp__sub_826C6AC8);
REX_EXTERN(sub_82AA2138);  // the calling thread's current camera, in r3

namespace {

constexpr u32 kAspectConstant = 0x820263A0;
constexpr float kAspect16x9 = 16.0f / 9.0f;
constexpr u32 kCameraFov = 512;

std::atomic<float> g_aspect{kAspect16x9};  // what the constant holds now

// Whether a call's aspect argument is the game's screen aspect, not another one (shadow maps,
// reflections, 4:3).
bool ScreenAspect(double aspect) {
  return std::fabs(aspect - double(g_aspect.load(std::memory_order_relaxed))) < 1e-4;
}

double Taller(double fov, float tall) { return 2.0 * std::atan(std::tan(fov * 0.5) * tall); }

// The aspect for tan(half angle * aspect) to give the 16:9 volume's width, widened by wide.
double VolumeAspect(double fov, float wide) {
  const double half = fov * 0.5;
  const double across = half * kAspect16x9;
  if (!(half > 0.005) || across > 1.5)
    return kAspect16x9;  // no usable angle: as the game does it
  return std::atan(std::tan(across) * wide) / half;
}

bool PlausibleFov(double fov) { return fov > 0.01 && fov < 3.1; }

}  // namespace

// From SvrOnFrame when the shape changes. False: the constant cannot be written, stay 16:9.
bool Wwe2k15SetCameraAspect(float aspect) {
  // The constant is in read-only data: its page is made writable once (as Kaiko does).
  static const bool writable = [] {
    auto *memory = REX_KERNEL_MEMORY();
    auto *heap = memory ? memory->LookupHeap(kAspectConstant) : nullptr;
    const bool ok = heap && heap->Protect(kAspectConstant & ~0xFFFu, 0x1000,
                                          rex::memory::kMemoryProtectRead |
                                              rex::memory::kMemoryProtectWrite);
    if (!ok)
      BD_WARN("[widescreen] camera aspect constant not writable: the picture stays 16:9");
    return ok;
  }();
  static const bool expected = [] {
    const float value = bd::mem::load<float>(kAspectConstant);
    const bool ok = std::fabs(value - kAspect16x9) < 1e-4f;
    if (!ok)
      BD_WARN("[widescreen] unexpected camera aspect {:.4f} in this game: the picture stays 16:9",
              value);
    return ok;
  }();
  if (!writable || !expected)
    return false;
  bd::mem::store<float>(kAspectConstant, aspect);
  g_aspect.store(aspect, std::memory_order_relaxed);
  return true;
}

// Perspective matrix: f1 vertical field of view, f2 aspect, f3 near, f4 far.
extern "C" REX_FUNC(sub_82AAD7D8) {
  float wide = 1.0f, tall = 1.0f;
  bd::gpu::SvrSceneShape(wide, tall);
  if (tall > 1.0f && ScreenAspect(ctx.f2.f64) && PlausibleFov(ctx.f1.f64))
    ctx.f1.f64 = double(float(Taller(ctx.f1.f64, tall)));
  __imp__sub_82AAD7D8(ctx, base);
}

// View volume: f1 near, f2 far, f3 vertical field of view, f4 aspect.
extern "C" REX_FUNC(sub_82B45118) {
  float wide = 1.0f, tall = 1.0f;
  bd::gpu::SvrSceneShape(wide, tall);
  if ((wide > 1.0f || tall > 1.0f) && ScreenAspect(ctx.f4.f64) && PlausibleFov(ctx.f3.f64)) {
    if (wide > 1.0f)
      ctx.f4.f64 = double(float(VolumeAspect(ctx.f3.f64, wide)));
    else
      ctx.f3.f64 = double(float(Taller(ctx.f3.f64, tall)));
  }
  __imp__sub_82B45118(ctx, base);
}

// The view volume built on its own: it reads the camera's field of view and the constant itself, so
// they are changed for the call, and only when needed (16:10, or an angle near 90 degrees on very
// wide screens): another thread may read them meanwhile.
extern "C" REX_FUNC(sub_826C6AC8) {
  float wide = 1.0f, tall = 1.0f;
  bd::gpu::SvrSceneShape(wide, tall);
  u32 camera = 0;
  float fov = 0.0f;
  if (wide > 1.0f || tall > 1.0f) {
    PPCContext c = ctx;
    sub_82AA2138(c, base);
    camera = c.r3.u32;
    fov = camera ? bd::mem::load<float>(camera + kCameraFov) : 0.0f;
  }
  if (!PlausibleFov(fov)) {
    __imp__sub_826C6AC8(ctx, base);
    return;
  }
  const float aspect = g_aspect.load(std::memory_order_relaxed);
  if (tall > 1.0f) {
    bd::mem::store<float>(camera + kCameraFov, float(Taller(fov, tall)));
    __imp__sub_826C6AC8(ctx, base);
    bd::mem::store<float>(camera + kCameraFov, fov);
  } else if (fov * 0.5f * aspect > 1.4f) {
    bd::mem::store<float>(kAspectConstant, float(VolumeAspect(fov, wide)));
    __imp__sub_826C6AC8(ctx, base);
    bd::mem::store<float>(kAspectConstant, aspect);
  } else {
    __imp__sub_826C6AC8(ctx, base);
  }
}
