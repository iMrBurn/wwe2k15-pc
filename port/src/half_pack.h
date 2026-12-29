// wwe2k15 - float to half as the console's vpkd3d128 (FLOAT16) does it: truncation, no rounding;
// NaN and anything above 65504 give 0x7FFF; the sign is kept. Shared by the hook (half_pack_hook.cpp) and its
// exhaustive test (tools/dev/half_pack_test.cpp).
#pragma once

#include <cstdint>

inline uint16_t Wwe2k15FloatBitsToHalf(uint32_t bits) {
  const uint32_t magnitude = bits & 0x7FFFFFFFu;
  const uint32_t sign = (bits >> 16) & 0x8000u;
  if (magnitude > 0x477FE000u) return static_cast<uint16_t>(sign | 0x7FFFu);  // > 65504.0f, infinity, NaN
  const uint32_t exponent = magnitude >> 23;
  const uint32_t mantissa = (magnitude & 0x7FE000u) >> 13;
  if (exponent > 0x70) return static_cast<uint16_t>(sign | (((exponent - 0x70) << 10) + mantissa));
  const uint32_t shift = 0x71 - exponent;
  return static_cast<uint16_t>(sign | (shift > 31 ? 0u : (0x400u + mantissa) >> shift));
}
