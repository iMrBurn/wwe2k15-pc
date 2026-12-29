// "ZLIB" entries packed again. The game's own are zlib level 9, and a changed entry may not grow (mod_core.h), so
// writing them stored (svrfmt's ZlibStore) would refuse most replaced pictures. A small DEFLATE compressor
// (RFC 1950 / 1951): hash chains with lazy matching, one dynamic Huffman block per 16K symbols.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <queue>
#include <vector>

#include "svrfmt/bytes.h"

namespace zlib_like {

using svrfmt::Bytes;

namespace detail {

struct BitWriter {
  Bytes& out;
  uint32_t bits = 0;
  int count = 0;
  void Put(uint32_t value, int n) {  // least significant bit first
    bits |= value << count;
    count += n;
    while (count >= 8) {
      out.push_back(uint8_t(bits));
      bits >>= 8;
      count -= 8;
    }
  }
  void Flush() {
    if (count) out.push_back(uint8_t(bits));
    bits = 0;
    count = 0;
  }
};

// Code lengths of a Huffman code over freq, none longer than limit; at least two symbols get a code (a complete
// code, which zlib asks for).
inline std::vector<uint8_t> Lengths(std::vector<uint32_t> freq, int limit) {
  size_t used = 0;
  for (const uint32_t f : freq) used += f != 0;
  for (size_t i = 0; used < 2 && i < freq.size(); ++i)
    if (!freq[i]) freq[i] = 1, ++used;
  std::vector<uint8_t> len(freq.size());
  for (;;) {
    std::vector<int> parent;
    std::vector<int> leaf(freq.size(), -1);
    using Item = std::pair<uint64_t, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> queue;
    for (size_t i = 0; i < freq.size(); ++i)
      if (freq[i]) {
        leaf[i] = int(parent.size());
        queue.push({freq[i], leaf[i]});
        parent.push_back(-1);
      }
    while (queue.size() > 1) {
      const Item a = queue.top();
      queue.pop();
      const Item b = queue.top();
      queue.pop();
      const int node = int(parent.size());
      parent.push_back(-1);
      parent[size_t(a.second)] = parent[size_t(b.second)] = node;
      queue.push({a.first + b.first, node});
    }
    int longest = 0;
    for (size_t i = 0; i < freq.size(); ++i) {
      int n = 0;
      for (int at = leaf[i]; at >= 0 && parent[size_t(at)] >= 0; at = parent[size_t(at)]) ++n;
      len[i] = uint8_t(n);
      longest = std::max(longest, n);
    }
    if (longest <= limit) return len;
    for (uint32_t& f : freq)
      if (f) f = (f + 1) / 2;  // flatter frequencies, shorter codes
  }
}

// The canonical codes of those lengths, bit-reversed (DEFLATE sends a code's top bit first).
inline std::vector<uint16_t> Codes(const std::vector<uint8_t>& len) {
  uint32_t count[16] = {}, next[16] = {};
  for (const uint8_t n : len) ++count[n];
  count[0] = 0;
  for (int n = 1; n < 16; ++n) next[n] = (next[n - 1] + count[n - 1]) << 1;
  std::vector<uint16_t> codes(len.size());
  for (size_t i = 0; i < len.size(); ++i) {
    if (!len[i]) continue;
    uint32_t c = next[len[i]]++, r = 0;
    for (int b = 0; b < len[i]; ++b) r |= ((c >> b) & 1) << (len[i] - 1 - b);
    codes[i] = uint16_t(r);
  }
  return codes;
}

inline constexpr uint16_t kLenBase[29] = {3,  4,  5,  6,  7,  8,  9,  10,  11,  13,  15,  17,  19,  23, 27,
                                          31, 35, 43, 51, 59, 67, 83, 99,  115, 131, 163, 195, 227, 258};
inline constexpr uint8_t kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                          2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
inline constexpr uint16_t kDistBase[30] = {1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
                                           33,   49,   65,   97,   129,  193,  257,  385,   513,   769,
                                           1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
inline constexpr uint8_t kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                           6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

inline int LenSymbol(int n) {
  int i = 28;
  while (kLenBase[i] > n) --i;
  return i;
}
inline int DistSymbol(int d) {
  int i = 29;
  while (kDistBase[i] > d) --i;
  return i;
}

struct Symbol {
  uint16_t value, dist;  // dist 0: value is a byte; else a match of `value` bytes
};

inline void Block(BitWriter& w, const std::vector<Symbol>& symbols, bool last) {
  std::vector<uint32_t> lit(286), dist(30);
  for (const Symbol& s : symbols) {
    if (!s.dist) {
      ++lit[s.value];
    } else {
      ++lit[size_t(257 + LenSymbol(s.value))];
      ++dist[size_t(DistSymbol(s.dist))];
    }
  }
  ++lit[256];  // end of block
  const auto lit_len = Lengths(lit, 15), dist_len = Lengths(dist, 15);
  size_t nlit = 286, ndist = 30;
  while (nlit > 257 && !lit_len[nlit - 1]) --nlit;
  while (ndist > 1 && !dist_len[ndist - 1]) --ndist;

  // The two tables' lengths, run-length coded (symbols 16, 17, 18).
  std::vector<uint8_t> all(lit_len.begin(), lit_len.begin() + ptrdiff_t(nlit));
  all.insert(all.end(), dist_len.begin(), dist_len.begin() + ptrdiff_t(ndist));
  std::vector<std::pair<uint8_t, uint8_t>> runs;  // (symbol, extra value)
  for (size_t i = 0; i < all.size();) {
    size_t n = 1;
    while (i + n < all.size() && all[i + n] == all[i]) ++n;
    if (!all[i] && n >= 3) {
      n = std::min<size_t>(n, 138);
      if (n >= 11) runs.push_back({18, uint8_t(n - 11)});
      else runs.push_back({17, uint8_t(n - 3)});
    } else {
      runs.push_back({all[i], 0});
      if (all[i] && n >= 4) {
        n = 1 + std::min<size_t>(n - 1, 6);
        runs.push_back({16, uint8_t(n - 4)});
      } else {
        n = 1;
      }
    }
    i += n;
  }
  std::vector<uint32_t> cl(19);
  for (const auto& r : runs) ++cl[r.first];
  const auto cl_len = Lengths(cl, 7);
  static constexpr uint8_t kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
  size_t ncl = 19;
  while (ncl > 4 && !cl_len[kOrder[ncl - 1]]) --ncl;

  const auto lit_code = Codes(lit_len), dist_code = Codes(dist_len), cl_code = Codes(cl_len);
  w.Put(last ? 1 : 0, 1);
  w.Put(2, 2);  // dynamic Huffman
  w.Put(uint32_t(nlit - 257), 5);
  w.Put(uint32_t(ndist - 1), 5);
  w.Put(uint32_t(ncl - 4), 4);
  for (size_t i = 0; i < ncl; ++i) w.Put(cl_len[kOrder[i]], 3);
  for (const auto& [s, extra] : runs) {
    w.Put(cl_code[s], cl_len[s]);
    if (s >= 16) w.Put(extra, s == 16 ? 2 : s == 17 ? 3 : 7);
  }
  for (const Symbol& s : symbols) {
    if (!s.dist) {
      w.Put(lit_code[s.value], lit_len[s.value]);
      continue;
    }
    const int l = LenSymbol(s.value), d = DistSymbol(s.dist);
    w.Put(lit_code[size_t(257 + l)], lit_len[size_t(257 + l)]);
    w.Put(uint32_t(s.value - kLenBase[l]), kLenExtra[l]);
    w.Put(dist_code[size_t(d)], dist_len[size_t(d)]);
    w.Put(uint32_t(s.dist - kDistBase[d]), kDistExtra[d]);
  }
  w.Put(lit_code[256], lit_len[256]);
}

}  // namespace detail

// A zlib stream (2-byte header, deflate, Adler-32).
inline Bytes Deflate(const Bytes& raw) {
  using namespace detail;
  Bytes out = {0x78, 0xDA};
  BitWriter w{out};
  const size_t n = raw.size();
  std::vector<int32_t> head(1 << 15, -1), prev(32768, -1);
  auto hash = [&](size_t i) {
    return size_t(((uint32_t(raw[i]) << 10) ^ (uint32_t(raw[i + 1]) << 5) ^ raw[i + 2]) & 0x7FFF);
  };
  auto insert = [&](size_t i) {
    if (i + 3 > n) return;
    const size_t h = hash(i);
    prev[i & 32767] = head[h];
    head[h] = int32_t(i);
  };
  auto longest = [&](size_t i, int& dist) {
    int best = 2;
    if (i + 3 > n) return 0;
    const int limit = int(std::min<size_t>(258, n - i));
    int32_t at = head[hash(i)];
    for (int chain = 4096; at >= 0 && i - size_t(at) <= 32768 && chain; --chain) {
      if (best < limit && raw[size_t(at) + size_t(best)] == raw[i + size_t(best)]) {
        int m = 0;
        while (m < limit && raw[size_t(at) + size_t(m)] == raw[i + size_t(m)]) ++m;
        if (m > best) {
          best = m;
          dist = int(i - size_t(at));
          if (m == limit) break;
        }
      }
      const int32_t next = prev[size_t(at) & 32767];
      if (next >= at) break;  // (an overwritten link)
      at = next;
    }
    return best >= 3 ? best : 0;
  };

  std::vector<Symbol> symbols;
  for (size_t i = 0; i < n;) {
    int dist = 0, next_dist = 0;
    const int len = longest(i, dist);
    insert(i);
    if (len && len < 258 && longest(i + 1, next_dist) > len) {  // lazy: a better match starts one byte on
      symbols.push_back({raw[i], 0});
      ++i;
    } else if (len) {
      symbols.push_back({uint16_t(len), uint16_t(dist)});
      for (int k = 1; k < len; ++k) insert(i + size_t(k));
      i += size_t(len);
    } else {
      symbols.push_back({raw[i], 0});
      ++i;
    }
    if (symbols.size() >= 16384 && i < n) {
      Block(w, symbols, false);
      symbols.clear();
    }
  }
  Block(w, symbols, true);
  w.Flush();
  uint32_t a = 1, b = 0;
  for (const uint8_t c : raw) {
    a = (a + c) % 65521;
    b = (b + a) % 65521;
  }
  svrfmt::AppBe32(out, (b << 16) | a);
  return out;
}

// `raw` as a "ZLIB" entry: compressed, or as is when that is not smaller (packed size == size means stored).
inline Bytes Encode(const Bytes& raw) {
  Bytes packed = Deflate(raw);
  if (packed.size() >= raw.size()) packed = raw;
  Bytes out = {'Z', 'L', 'I', 'B'};
  svrfmt::AppLe32(out, 0x1230);
  svrfmt::AppLe32(out, uint32_t(packed.size()));
  svrfmt::AppLe32(out, uint32_t(raw.size()));
  svrfmt::App(out, packed);
  return out;
}

inline bool IsZlib(const Bytes& b) { return b.size() >= 16 && !std::memcmp(b.data(), "ZLIB", 4); }

}  // namespace zlib_like
