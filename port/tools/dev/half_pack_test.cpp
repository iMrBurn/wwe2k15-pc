// Runs every 32-bit float through src/half_pack.h and through the formula the recompiler emits for
// vpkd3d128 FLOAT16 (copied from rexglue's build_vpkd3d128). Exit 0 = identical on all 2^32 inputs.
//   clang-cl /O2 /EHsc /std:c++20 half_pack_test.cpp /Fe:half_pack_test.exe
#include <cstdio>
#include <cstring>

#include "../../src/half_pack.h"

static uint16_t Reference(uint32_t source) {
  uint32_t abs = source & 0x7FFFFFFF;
  float f;
  std::memcpy(&f, &abs, 4);
  const uint8_t e = (f != f) || (f > 65504.0f) ? 0xFF : static_cast<uint8_t>((source & 0x7f800000) >> 23);
  const uint16_t m = e != 0xFF ? static_cast<uint16_t>((source & 0x7FE000) >> 13) : 0;
  uint16_t half = e != 0xFF
                      ? (e > 0x70 ? (((e - 0x70) << 10) + m) : (0x71 - e > 31 ? 0x0 : ((0x400 + m) >> (0x71 - e))))
                      : 0x7FFF;
  half |= (source & 0x80000000) >> 16;  // with a separate source register
  return half;
}

int main() {
  uint32_t bits = 0;
  uint64_t bad = 0;
  do {
    if (Wwe2k15FloatBitsToHalf(bits) != Reference(bits) && bad++ < 5)
      std::printf("differs: %08X native %04X reference %04X\n", bits, Wwe2k15FloatBitsToHalf(bits), Reference(bits));
  } while (++bits != 0);
  std::printf("half_pack_test: %llu differences out of 4294967296\n", static_cast<unsigned long long>(bad));
  return bad ? 1 : 0;
}
