// PS2 SmackDown discs, read in place: their superstars (by name) and each attire's pictures.
//
// Vendored from WWE '12 PC's port/src/modmaker/ps2_star.h (iMrBurn/wwe12-pc 2.1.0, GPL-3.0), which is rewritten in C++
// from the Python tools of Kaiko's WWE SmackDown vs. Raw 2011 PC port (ps2_char.py, ps2_records.py, ps2_port.py):
// Copyright (c) 2026 KaikoClanworth1 and the SvR 2011 PC port contributors, MIT licence,
// https://github.com/KaikoClanworth1/wwe-svr2011-pc . Disc serials and ids from that project's disc list, through
// WWE '12 PC's game_discs.h. The model-to-game conversion is left out. NOT yet tried on a PS2 wrestling disc here.
#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "source.h"
#include "svrfmt/pac.h"
#include "svrfmt/texture.h"

namespace disc {
using GameDisc = mm::Source;
}

namespace ps2_star {

struct Ps2Game {
  uint32_t title;  // (an id of ours, "P2"; as WWE '12 PC's)
  const char* name;
  const char* serials;  // Europe first, then USA
};
inline constexpr Ps2Game kGames[] = {
    {0x50320001, "WWF SmackDown! Just Bring It", "SLES_504.77 SLUS_203.16 SLUS_202.69 SLUS_201.22"},
    {0x50320002, "WWE SmackDown! Shut Your Mouth", "SLES_512.83 SLUS_204.83 SLUS_205.12"},
    {0x50320003, "WWE SmackDown! Here Comes the Pain", "SLES_520.36 SLUS_207.87"},
    {0x50320004, "WWE SmackDown! vs. Raw", "SLES_527.81 SLUS_210.60 SLUS_209.36"},
    {0x50320005, "WWE SmackDown! vs. Raw 2006", "SLES_536.76 SLUS_212.86 SLUS_211.34"},
    {0x50320006, "WWE SmackDown vs. Raw 2007", "SLES_544.89 SLUS_214.27"},
    {0x50320007, "WWE SmackDown vs. Raw 2008", "SLES_548.79 SLUS_216.45"},
    {0x50320008, "WWE SmackDown vs. Raw 2009", "SLES_552.51 SLUS_218.10"},
    {0x50320009, "WWE SmackDown vs. Raw 2010", "SLES_555.45 SLUS_219.01"},
    {0x5032000A, "WWE SmackDown vs. Raw 2011", "SLES_556.35 SLUS_219.39"},
};

inline const Ps2Game* GameOf(const std::string& serial) {
  for (const Ps2Game& g : kGames)
    if (serial.size() == 11 && std::string(g.serials).find(serial) != std::string::npos) return &g;
  return nullptr;
}

}  // namespace ps2_star

namespace ps2_star {

using Bytes = std::vector<uint8_t>;

namespace detail {

inline uint32_t U32(const Bytes &d, size_t o) { return o + 4 <= d.size() ? uint32_t(d[o] | d[o + 1] << 8 | d[o + 2] << 16 | uint32_t(d[o + 3]) << 24) : 0; }
inline uint16_t U16(const Bytes &d, size_t o) { return o + 2 <= d.size() ? uint16_t(d[o] | d[o + 1] << 8) : 0; }
inline float F32(const Bytes &d, size_t o) {
  const uint32_t u = U32(d, o);
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}
inline std::string CStr(const Bytes &d, size_t o, size_t n) {
  std::string s;
  for (size_t i = 0; i < n && o + i < d.size() && d[o + i]; ++i)
    s += char(d[o + i]);
  return s;
}
inline std::string Lower(std::string s) {
  for (auto &c : s)
    c = char(std::tolower(uint8_t(c)));
  return s;
}
inline bool IsHex(const std::string &s) {
  return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return std::isxdigit(uint8_t(c)) != 0; });
}

// An inner PAC -> {id: bytes} (BPE'd ones unpacked).
inline std::map<uint16_t, Bytes> Pac(const Bytes &d) {
  std::map<uint16_t, Bytes> out;
  if (d.size() < 8 || std::memcmp(d.data(), "PAC ", 4))
    return out;
  const uint32_t n = U32(d, 4);
  const size_t base = 8 + size_t(8) * n;
  for (uint32_t i = 0; i < n && 16 + 8 * size_t(i) <= d.size(); ++i) {
    const size_t e = 8 + 8 * size_t(i);
    const size_t o = d[e + 2] | d[e + 3] << 8 | size_t(d[e + 4]) << 16, s = d[e + 5] | d[e + 6] << 8 | size_t(d[e + 7]) << 16;
    if (base + o + s > d.size())
      continue;
    Bytes b(d.begin() + std::ptrdiff_t(base + o), d.begin() + std::ptrdiff_t(base + o + s));
    if (svrfmt::IsBpe(b)) {
      Bytes u;
      if (svrfmt::BpeDecode(b, u))
        b = std::move(u);
    }
    out[U16(d, e)] = std::move(b);
  }
  return out;
}

// A character archive's table (DPAC / DPK8) -> {model id: (offset, size)} (ps2_char.dpac / dpk8).
inline void ArchiveTable(const Bytes &h, std::map<uint32_t, std::pair<uint64_t, uint32_t>> &out, bool &dpk8) {
  dpk8 = h.size() >= 4 && !std::memcmp(h.data(), "DPK8", 4);
  if (h.size() < 0x4000 || (!dpk8 && std::memcmp(h.data(), "DPAC", 4)))
    return;
  size_t off = 0x800;
  while (off + 8 <= 0x4000 && (h[off] | h[off + 1] | h[off + 2] | h[off + 3])) {
    const std::string tag = CStr(h, off, 4);
    const bool emd = tag.rfind("EMD", 0) == 0;
    if (dpk8) {
      uint32_t n = U32(h, off + 4);
      const size_t es = n & 0x4000 ? 12 : 8;
      n &= 0x3FFF;
      const size_t cnt = es == 12 ? n / 3 : n / 2;  // (the count field in 4-byte words)
      for (size_t i = 0; i < cnt; ++i) {
        const size_t p = off + 8 + es * i;
        if (p + es > h.size())
          return;
        std::string name = CStr(h, p, es - 4);
        while (!name.empty() && name.back() == ' ')
          name.pop_back();
        if (emd && IsHex(name))
          out[uint32_t(std::stoul(name, nullptr, 16))] = {0x4000 + uint64_t(U16(h, p + es - 4)) * 0x800,
                                                          uint32_t(U16(h, p + es - 2)) * 0x100};
      }
      off += 8 + es * cnt;
      continue;
    }
    const uint16_t n = U16(h, off + 4), start = U16(h, off + 6);
    if (n & 0x8000) {  // numbered: {u16 id, u16 size / 0x100}, one after another from the start sector
      uint64_t pos = 0x4000 + uint64_t(start) * 0x800;
      for (size_t i = 0; i < size_t(n & 0x7FFF); ++i) {
        const uint32_t sz = uint32_t(U16(h, off + 10 + 4 * i)) * 0x100;
        if (emd)
          out[U16(h, off + 8 + 4 * i)] = {pos, sz};
        pos += (sz + 0x7FF) & ~uint64_t(0x7FF);
      }
      off += 8 + 4 * size_t(n & 0x7FFF);
    } else {  // named: {name4, u16 sector, u16 size / 0x100}; the count field in 4-byte words
      size_t cnt = 0;
      for (; cnt < size_t(n / 2) && off + 16 + 8 * cnt <= h.size(); ++cnt) {
        const size_t p = off + 8 + 8 * cnt;
        const std::string name = CStr(h, p, 4);
        if (name.empty())
          break;
        if (emd && IsHex(name))
          out[uint32_t(std::stoul(name, nullptr, 16))] = {0x4000 + uint64_t(U16(h, p + 4)) * 0x800,
                                                          uint32_t(U16(h, p + 6)) * 0x100};
      }
      off += 8 + 8 * cnt;
    }
  }
}

}  // namespace detail

// ---- YOBJ

struct Node {
  std::string name;
  int parent = -1;
  double world[4][4] = {};  // (row vectors: p' = p * world)
};
struct StripVertex {
  uint32_t v = 0;
  float s = 0, t = 0;
  uint32_t color = 0xFFFFFFFF;  // (ARGB: an arena's baked light, ps2_arena.h)
};
struct Sub {
  uint32_t tex = 0;
  std::vector<std::vector<StripVertex>> strips;
  Bytes mat;  // (0xC0 bytes: flags at +0x24)
};
struct Mesh {
  std::vector<std::array<double, 3>> pos, nrm;
  std::vector<std::vector<std::pair<int, double>>> infl;  // (node, weight)
  std::vector<Sub> subs;
};
struct Yobj {
  std::string name;
  std::vector<std::string> textures;
  std::vector<Node> nodes;
  std::vector<Mesh> meshes;
  int Vertices() const {
    size_t n = 0;
    for (const auto &m : meshes)
      n += m.pos.size();
    return int(n);
  }
};

inline bool ReadYobj(const Bytes &d, Yobj &y, std::string *why = nullptr) {
  using namespace detail;
  y = Yobj{};
  auto fail = [&](const std::string &w) {
    if (why)
      *why = w;
    return false;
  };
  if (d.size() < 0x34 || std::memcmp(d.data(), "YOBJ", 4))
    return fail("not a YOBJ model");
  const size_t B = 8;
  const uint32_t nmesh = U32(d, 0x18), nnode = U32(d, 0x1C), ntex = U32(d, 0x20);
  if (nmesh > 4096 || nnode > 1024 || ntex > 1024)
    return fail("a YOBJ out of bounds");
  y.name = CStr(d, U32(d, 0x30) + B, 16);
  for (uint32_t i = 0; i < ntex; ++i)
    y.textures.push_back(CStr(d, U32(d, 0x2C) + B + 16 * size_t(i), 16));
  const size_t pn = U32(d, 0x28) + B;
  for (uint32_t i = 0; i < nnode; ++i) {
    const size_t e = pn + 0x50 * size_t(i);
    if (e + 0x50 > d.size())
      return fail("a YOBJ node out of bounds");
    Node nd;
    nd.name = CStr(d, e, 16);
    const double rx = F32(d, e + 32), ry = F32(d, e + 36), rz = F32(d, e + 40);
    const double cx = std::cos(rx), sx = std::sin(rx), cy = std::cos(ry), sy = std::sin(ry), cz = std::cos(rz), sz = std::sin(rz);
    const double X[3][3] = {{1, 0, 0}, {0, cx, sx}, {0, -sx, cx}}, Y[3][3] = {{cy, 0, -sy}, {0, 1, 0}, {sy, 0, cy}},
                 Z[3][3] = {{cz, sz, 0}, {-sz, cz, 0}, {0, 0, 1}};
    double XY[3][3] = {}, T[4][4] = {};
    for (int r = 0; r < 3; ++r)
      for (int c = 0; c < 3; ++c)
        for (int k = 0; k < 3; ++k)
          XY[r][c] += X[r][k] * Y[k][c];
    for (int r = 0; r < 3; ++r)
      for (int c = 0; c < 3; ++c)
        for (int k = 0; k < 3; ++k)
          T[r][c] += XY[r][k] * Z[k][c];
    for (int c = 0; c < 3; ++c)
      T[3][c] = F32(d, e + 16 + 4 * size_t(c));
    T[3][3] = 1;
    const int parent = int(U32(d, e + 48));
    if (parent >= 0 && parent < int(i)) {
      nd.parent = parent;
      const auto &P = y.nodes[size_t(parent)].world;
      for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) {
          double s = 0;
          for (int k = 0; k < 4; ++k)
            s += T[r][k] * P[k][c];
          nd.world[r][c] = s;
        }
    } else {
      std::memcpy(nd.world, T, sizeof(T));
    }
    y.nodes.push_back(std::move(nd));
  }
  const size_t pm = U32(d, 0x24) + B;
  for (uint32_t mi = 0; mi < nmesh; ++mi) {
    const size_t e = pm + 0x40 * size_t(mi);
    if (e + 0x40 > d.size())
      return fail("a YOBJ mesh out of bounds");
    const uint32_t nbat = U32(d, e), nsub = U32(d, e + 4);
    const size_t pb = U32(d, e + 8) + B, ps = U32(d, e + 0xC) + B;
    size_t pw = U32(d, e + 0x1C) + B;
    Mesh m;
    uint32_t left = 0;
    for (uint32_t bi = 0; bi < nbat; ++bi) {
      const size_t q = pb + 0x20 * size_t(bi);
      const uint32_t cnt = U32(d, q), ninf = U32(d, q + 4);
      const size_t pp = U32(d, q + 8) + B, pnn = U32(d, q + 12) + B;
      if (ninf < 1 || ninf > 4)
        return fail("a batch with " + std::to_string(ninf) + " influences");
      if (pp + 16 * size_t(cnt) > d.size() || pnn + 16 * size_t(cnt) > d.size())
        return fail("a YOBJ batch out of bounds");
      int nodes[4];
      for (int k = 0; k < 4; ++k)
        nodes[k] = int(U32(d, q + 16 + 4 * size_t(k))) - 1;
      for (uint32_t v = 0; v < cnt; ++v) {
        m.pos.push_back({F32(d, pp + 16 * v), F32(d, pp + 16 * v + 4), F32(d, pp + 16 * v + 8)});
        m.nrm.push_back({F32(d, pnn + 16 * v), F32(d, pnn + 16 * v + 4), F32(d, pnn + 16 * v + 8)});
      }
      if (ninf == 1) {
        for (uint32_t v = 0; v < cnt; ++v)
          m.infl.push_back({{nodes[0], 1.0}});
        left = 0;
        continue;
      }
      for (uint32_t v = 0; v < cnt; ++v) {
        if (!left) {  // (a new run: its VIF tag)
          const uint32_t tag = U32(d, pw + 12);
          if (tag >> 24 != 0x6C)
            return fail("no weights tag");
          left = (tag >> 16) & 0xFF;
          pw += 16;
        }
        if (pw + 16 > d.size())
          return fail("the weights out of bounds");
        std::vector<std::pair<int, double>> l;
        for (uint32_t k = 0; k < ninf; ++k)
          if (const float w = F32(d, pw + 4 * k); w > 0)
            l.push_back({nodes[k], w});
        pw += 16;
        --left;
        m.infl.push_back(std::move(l));
      }
    }
    for (uint32_t si = 0; si < nsub; ++si) {
      const size_t s = ps + 0xD0 * size_t(si);
      if (s + 0xD0 > d.size())
        return fail("a YOBJ submesh out of bounds");
      Sub sub;
      sub.tex = U32(d, s + 0x28);
      sub.mat.assign(d.begin() + std::ptrdiff_t(s), d.begin() + std::ptrdiff_t(s + 0xC0));
      const uint32_t npk = U32(d, s + 0xC4);
      const size_t pt = U32(d, s + 0xC8) + B;
      for (uint32_t k = 0; k < npk; ++k) {
        const uint32_t nvk = U32(d, pt + 16 * size_t(k) + 8);
        const size_t pd = U32(d, pt + 16 * size_t(k) + 12) + B;
        if (pd + 32 * size_t(nvk) > d.size())
          return fail("a strip out of bounds");
        std::vector<StripVertex> strip;
        for (uint32_t j = 0; j < nvk; ++j) {
          float q = F32(d, pd + 32 * j + 8);
          if (q == 0)
            q = 1;
          auto c8 = [&](size_t k) {
            const float f = F32(d, pd + 32 * j + 16 + 4 * k) * 255.f + 0.5f;
            return uint32_t(f > 255 ? 255 : f > 0 ? int(f) : 0);
          };
          strip.push_back({U32(d, pd + 32 * j + 12), F32(d, pd + 32 * j) / q, F32(d, pd + 32 * j + 4) / q,
                           c8(3) << 24 | c8(0) << 16 | c8(1) << 8 | c8(2)});
        }
        sub.strips.push_back(std::move(strip));
      }
      m.subs.push_back(std::move(sub));
    }
    if (m.infl.size() != m.pos.size())
      return fail("weights and vertices don't match");
    y.meshes.push_back(std::move(m));
  }
  return true;
}

// A YOBJ's vertex count only (its batches' counts).
inline int YobjVertices(const Bytes &d) {
  using namespace detail;
  if (d.size() < 0x34 || std::memcmp(d.data(), "YOBJ", 4))
    return 0;
  const uint32_t nmesh = std::min<uint32_t>(U32(d, 0x18), 4096);
  const size_t pm = U32(d, 0x24) + 8;
  int n = 0;
  for (uint32_t mi = 0; mi < nmesh; ++mi) {
    const size_t e = pm + 0x40 * size_t(mi);
    const uint32_t nbat = std::min<uint32_t>(U32(d, e), 4096);
    const size_t pb = U32(d, e + 8) + 8;
    for (uint32_t bi = 0; bi < nbat; ++bi)
      n += int(std::min<uint32_t>(U32(d, pb + 0x20 * size_t(bi)), 65536));
  }
  return n;
}

// ---- pictures

// RTX3 -> RGBA (alpha 0..255). size: the bank entry's size (some games' header offsets are 8 bytes short: then taken
// from the block's end).
inline bool Rtx3(const Bytes &t, size_t size, svrfmt::Image &img) {
  using namespace detail;
  if (t.size() < 0x40 || std::memcmp(t.data(), "RTX3", 4))
    return false;
  const uint64_t h23 = U32(t, 8) | uint64_t(U32(t, 12)) << 32;
  const uint32_t psm = uint32_t(h23 >> 20) & 0x3F, h8 = U32(t, 32);
  const int w = int(h8 & 0xFFFF), hh = int(h8 >> 16);
  size_t po = U32(t, 40), co = U32(t, 60);
  if (w <= 0 || hh <= 0 || w > 4096 || hh > 4096)
    return false;
  const size_t np = size_t(w) * size_t(hh);
  if (size && (psm == 0x13 || psm == 0x14)) {
    const size_t pal_bytes = psm == 0x13 ? 1024 : 64, pix_bytes = psm == 0x13 ? np : np / 2;
    const long long delta = (long long)size - (long long)pal_bytes - (long long)co;
    if ((delta == 4 || delta == 8 || delta == 16) && po + size_t(delta) + pix_bytes == co + size_t(delta))
      po += size_t(delta), co += size_t(delta);
  }
  img.w = w, img.h = hh;
  img.rgba.assign(np * 4, 0);
  auto a2 = [](uint8_t a) { return uint8_t(std::min(255, a * 2)); };
  if (psm == 0x00) {
    if (po + np * 4 > t.size())
      return false;
    for (size_t i = 0; i < np; ++i) {
      std::memcpy(&img.rgba[i * 4], &t[po + i * 4], 3);
      img.rgba[i * 4 + 3] = a2(t[po + i * 4 + 3]);
    }
    return true;
  }
  if (psm != 0x13 && psm != 0x14)
    return false;
  const size_t ncol = psm == 0x13 ? 256 : 16;
  if (co + ncol * 4 > t.size() || po + (psm == 0x13 ? np : np / 2) > t.size())
    return false;
  std::array<std::array<uint8_t, 4>, 256> pal{};
  for (size_t i = 0; i < ncol; ++i) {
    const size_t si = psm == 0x13 ? ((i & 0xE7) | ((i & 8) << 1) | ((i & 16) >> 1)) : i;  // (CSM1 swizzle)
    for (int c = 0; c < 3; ++c)
      pal[i][size_t(c)] = t[co + si * 4 + size_t(c)];
    pal[i][3] = a2(t[co + si * 4 + 3]);
  }
  for (size_t i = 0; i < np; ++i) {
    const uint8_t ix = psm == 0x13 ? t[po + i] : uint8_t(i & 1 ? t[po + i / 2] >> 4 : t[po + i / 2] & 15);
    std::memcpy(&img.rgba[i * 4], pal[ix].data(), 4);
  }
  return true;
}

// A texture bank (entry 9) -> {lower-case name: picture}.
inline std::map<std::string, svrfmt::Image> TexBank(const Bytes &d) {
  using namespace detail;
  std::map<std::string, svrfmt::Image> out;
  const uint32_t n = std::min<uint32_t>(U32(d, 0), 1024);
  for (uint32_t i = 0; i < n; ++i) {
    const size_t e = 0x10 + 0x20 * size_t(i);
    if (e + 0x20 > d.size())
      break;
    const uint32_t size = U32(d, e + 20), off = U32(d, e + 24);
    if (off >= d.size())
      continue;
    const Bytes t(d.begin() + off, d.begin() + std::ptrdiff_t(std::min<size_t>(d.size(), size_t(off) + size + 0x40)));
    svrfmt::Image img;
    if (Rtx3(t, size, img))
      out[Lower(CStr(d, e, 16))] = std::move(img);
  }
  return out;
}

// TIM2 (its first picture) -> RGBA: 32 / 24-bit, or 8 / 4-bit with a CLUT (CT32, CT24, CT16; CSM1 unless CSM2).
inline bool Tim2(Bytes b, svrfmt::Image &img) {
  using namespace detail;
  if (b.size() < 0x30 || std::memcmp(b.data(), "TIM2", 4))
    return false;
  if (b[5] == 1 && b.size() > 0x80)  // (format 1: the picture header 128-byte aligned)
    b.erase(b.begin() + 16, b.begin() + 0x80);
  const uint32_t img_size = U32(b, 24);
  const uint16_t hdr = U16(b, 28), ncol = U16(b, 30);
  const uint8_t clut_type = b[34], img_type = b[35];
  const int w = U16(b, 36), h = U16(b, 38);
  const size_t data = 16 + size_t(hdr), np = size_t(w) * size_t(h);
  if (!w || !h)
    return false;
  img.w = w, img.h = h;
  img.rgba.assign(np * 4, 255);
  auto a2 = [](uint8_t a) { return uint8_t(std::min(255, a * 2)); };
  if (img_type == 3 || img_type == 2) {
    const size_t bpp = img_type == 3 ? 4 : 3;
    if (data + np * bpp > b.size())
      return false;
    for (size_t i = 0; i < np; ++i) {
      std::memcpy(&img.rgba[i * 4], &b[data + i * bpp], 3);
      img.rgba[i * 4 + 3] = bpp == 4 ? a2(b[data + i * 4 + 3]) : 255;
    }
    return true;
  }
  if (img_type != 4 && img_type != 5)
    return false;
  const size_t cp = data + img_size, ct = clut_type & 0x1F;
  std::vector<std::array<uint8_t, 4>> pal(ncol);
  for (size_t i = 0; i < ncol; ++i) {
    if (ct == 3 && cp + i * 4 + 4 <= b.size())
      pal[i] = {b[cp + i * 4], b[cp + i * 4 + 1], b[cp + i * 4 + 2], a2(b[cp + i * 4 + 3])};
    else if (ct == 2 && cp + i * 3 + 3 <= b.size())
      pal[i] = {b[cp + i * 3], b[cp + i * 3 + 1], b[cp + i * 3 + 2], 255};
    else if (cp + i * 2 + 2 <= b.size()) {
      const uint16_t v = U16(b, cp + i * 2);
      pal[i] = {uint8_t((v & 31) << 3), uint8_t(((v >> 5) & 31) << 3), uint8_t(((v >> 10) & 31) << 3),
                uint8_t(v & 0x8000 ? 255 : 0)};
    }
  }
  if (img_type == 5 && !(clut_type & 0x80)) {
    auto p2 = pal;
    for (size_t i = 0; i < pal.size(); ++i) {
      const size_t si = (i & 0xE7) | ((i & 8) << 1) | ((i & 16) >> 1);
      if (si < p2.size())
        pal[i] = p2[si];
    }
  }
  if (data + (img_type == 5 ? np : np / 2) > b.size() || pal.empty())
    return false;
  for (size_t i = 0; i < np; ++i) {
    const size_t ix = img_type == 5 ? b[data + i] : (i & 1 ? b[data + i / 2] >> 4 : b[data + i / 2] & 15);
    std::memcpy(&img.rgba[i * 4], pal[std::min(ix, pal.size() - 1)].data(), 4);
  }
  return true;
}

// ---- the games

class Game {
 public:
  enum Kind { kYukes, kSym, kJbi };

  // The disc's character archives (ps2_char.Yukes / SYM / JBI).
  bool Open(const disc::GameDisc &d, std::string *why = nullptr) {
    disc_ = &d;
    entries_.clear();
    verts_.clear();
    chars_.clear();
    const bool root_ch = d.SizeOf("CH.PAC") > 0, pac_ch = d.SizeOf("PAC/CH.PAC") > 0;
    kind_ = root_ch && !pac_ch ? kJbi : d.SizeOf("PAC/DJ.PAC") > 0 && d.SizeOf("PAC/FINKEL.PAC") > 0 ? kSym : kYukes;
    old_materials_ = kind_ != kYukes || hctp_;
    for (const char *p : {"PAC/CH.PAC", "PAC/CH2.PAC", "PAC/CH3.PAC", "PAC/CH/CH.PAC", "PAC/CH/CH2.PAC",
                          "PAC/CH/CH3.PAC", "CH.PAC", "CH2.PAC"}) {
      Bytes head;
      if (d.SizeOf(p) < 0x4000 || !d.ReadPart(p, 0, 0x4000, head))
        continue;
      std::map<uint32_t, std::pair<uint64_t, uint32_t>> t;
      bool k8 = false;
      detail::ArchiveTable(head, t, k8);
      for (const auto &[id, loc] : t)
        entries_[id] = {p, loc.first, loc.second};
      dpk8_ |= k8 && !t.empty();
    }
    if (entries_.empty()) {
      if (why)
        *why = "no character archive (CH.PAC) on this disc";
      return false;
    }
    return true;
  }
  // HCTP's materials (old flags) though its archives are SvR 2004's kind: set by the caller from the disc's title.
  void SetOldMaterials(bool v) { old_materials_ = v || kind_ != kYukes; }
  bool OldMaterials() const { return old_materials_; }
  Kind kind() const { return kind_; }
  size_t Entries() const { return entries_.size(); }

  // An entry's PAC.
  std::map<uint16_t, Bytes> Entry(uint32_t id) const {
    const auto it = entries_.find(id);
    Bytes b;
    if (it == entries_.end() || !disc_->ReadPart(it->second.path, it->second.off, it->second.size, b))
      return {};
    return detail::Pac(b);
  }
  // A model's vertex count (0: none), cached.
  int Vertices(uint32_t id) {
    if (const auto it = verts_.find(id); it != verts_.end())
      return it->second;
    const auto e = Entry(id);
    const auto m = e.find(2);
    return verts_[id] = m == e.end() ? 0 : YobjVertices(m->second);
  }

  // {character: {attire: model id}}: each attire's biggest model (gear under 600 vertices). progress(done, total).
  const std::map<int, std::map<int, uint32_t>> &Characters(const std::function<void(size_t, size_t)> &progress = {}) {
    if (!chars_.empty())
      return chars_;
    size_t done = 0;
    for (const auto &[id, loc] : entries_) {
      Vertices(id);
      if (progress)
        progress(++done, entries_.size());
    }
    if (kind_ == kJbi) {
      for (const auto &[id, n] : verts_)
        if (n >= kGearVerts)
          chars_[int(id)][0] = id;
      return chars_;
    }
    if (kind_ == kSym) {  // (ids character * 16 + n: 0/1, 2/3, 4/5 an attire's detailed and match body; 6-9 more)
      for (const auto &[id, n] : verts_) {
        const int ch = int(id >> 4), k = int(id & 15);
        if (k <= 5 && n > 0) {
          auto &ats = chars_[ch];
          if (!ats.count(k / 2) || k % 2 == 0)
            ats[k / 2] = id;
        }
      }
      for (const auto &[id, n] : verts_) {
        const int ch = int(id >> 4), k = int(id & 15);
        if (k < 6 || k > 9 || n < kGearVerts)
          continue;
        auto &ats = chars_[ch];
        ats[ats.empty() ? 0 : ats.rbegin()->first + 1] = id;
      }
      return chars_;
    }
    std::map<std::pair<int, int>, uint32_t> best;
    for (const auto &[id, n] : verts_) {
      const auto key = Group(id);
      if (n >= kGearVerts && (!best.count(key) || n > verts_[best[key]]))
        best[key] = id;
    }
    for (const auto &[key, id] : best)
      chars_[key.first][key.second] = id;
    return chars_;
  }

  // A model: its body, its attached parts, its pictures by lower-case name.
  bool Model(uint32_t id, Yobj &body, std::vector<Yobj> &parts, std::map<std::string, svrfmt::Image> &tex,
             std::string *why = nullptr) const {
    auto e = Entry(id);
    if (!e.count(2))
      return why && (*why = "no model in this entry", true), false;
    if (!ReadYobj(e[2], body, why))
      return false;
    parts.clear();
    for (uint16_t k : kind_ == kJbi ? std::vector<uint16_t>{6, 7} : std::vector<uint16_t>{6, 7, 26, 27}) {
      Yobj p;
      if (e.count(k) && ReadYobj(e[k], p))
        parts.push_back(std::move(p));
    }
    tex.clear();
    if (kind_ == kJbi) {  // (one 1024 x 128 strip for every texture name)
      svrfmt::Image strip;
      if (e.count(1) && Tim2(e[1], strip)) {
        for (const auto &n : body.textures)
          tex[detail::Lower(n)] = strip;
        for (const auto &p : parts)
          for (const auto &n : p.textures)
            tex[detail::Lower(n)] = strip;
      }
    } else if (e.count(9)) {
      tex = TexBank(e[9]);
    }
    return true;
  }

 private:
  static constexpr int kGearVerts = 600;
  std::pair<int, int> Group(uint32_t id) const {
    if (dpk8_) {  // ("00020101": superstar 201 (its digits as hex), attire 0, part 1)
      char raw[16];
      snprintf(raw, sizeof(raw), "%08x", id);
      return {int(std::stoul(std::string(raw + 3, 3), nullptr, 16)), raw[6] >= 'a' ? raw[6] - 'a' + 10 : raw[6] - '0'};
    }
    return {int(id >> 8), int((id >> 4) & 15)};
  }
  struct Loc {
    std::string path;
    uint64_t off = 0;
    uint32_t size = 0;
  };
  const disc::GameDisc *disc_ = nullptr;
  Kind kind_ = kYukes;
  bool dpk8_ = false, old_materials_ = false, hctp_ = false;
  std::map<uint32_t, Loc> entries_;
  std::map<uint32_t, int> verts_;
  std::map<int, std::map<int, uint32_t>> chars_;
};

// ---- the superstars' names (Kaiko's ps2_records.py / ps2_port.py)

// The records of a disc's CHAR group in `file` (its directory at 0x800, the data at 0x4000): the entry `entry`'s ("ALL",
// "DAT", "PRO": a PAC of records), or without one the entries named by a number; by record number. Empty if none.
inline std::map<int, Bytes> CharRecords(const disc::GameDisc &d, const char *file, const char *entry) {
  using namespace detail;
  std::map<int, Bytes> recs;
  Bytes head;
  if (d.SizeOf(file) < 0x4000 || !d.ReadPart(file, 0, 0x4000, head))
    return recs;
  size_t i = 0x800;
  while (i + 8 <= 0x4000 && (head[i] | head[i + 1] | head[i + 2] | head[i + 3])) {
    const std::string tag = CStr(head, i, 4);
    const uint16_t n = U16(head, i + 4);
    if (n & 0x8000) {
      i += 8 + 4 * size_t(n & 0x7FFF);
      continue;
    }
    for (size_t k = 0; k < size_t(n / 2); ++k) {
      const size_t q = i + 8 + 8 * k;
      std::string name = CStr(head, q, 4);
      while (!name.empty() && name.back() == ' ')
        name.pop_back();
      if (tag != "CHAR")
        continue;
      const uint64_t off = 0x4000 + uint64_t(U16(head, q + 4)) * 0x800;
      const uint32_t size = uint32_t(U16(head, q + 6)) * 0x100;
      Bytes b;
      if (!entry) {
        if (!name.empty() && std::all_of(name.begin(), name.end(), [](char c) { return c >= '0' && c <= '9'; }) &&
            d.ReadPart(file, off, size, b))
          recs[std::stoi(name)] = std::move(b);
      } else if (name == entry && d.ReadPart(file, off, size, b)) {
        for (auto &[id, r] : Pac(b))
          recs[id] = std::move(r);
      }
    }
    i += 8 + 8 * size_t(n / 2);
  }
  return recs;
}

// The game's CHAR records -> {record number: name}, people only (edit slots, DLC, dummies, staff left out). Where:
// JBI M.PAC, SYM PAC/M.PAC (CHAR entries "0000".. = records), HCTP / SvR 2004 PAC/M.PAC "ALL ", SvR 2006 PAC/M.PAC
// "DAT ", PS2 2007 / 2008 PAC/MISC.PAC "DAT ", PS2 2009-2011 PAC/CH/CHETC.PAC "DAT " (a PAC of BPE'd records).
inline std::map<int, std::string> Names(const disc::GameDisc &d, uint32_t title) {
  using namespace detail;
  struct Spec {
    uint32_t title;
    const char *file, *entry;
    size_t at, len;
  };
  static constexpr Spec kSpecs[] = {
      {0x50320001, "M.PAC", nullptr, 0xF2, 30},           {0x50320002, "PAC/M.PAC", nullptr, 0xF8, 30},
      {0x50320003, "PAC/M.PAC", "ALL", 0x116, 30},        {0x50320004, "PAC/M.PAC", "ALL", 0x136, 30},
      {0x50320005, "PAC/M.PAC", "DAT", 0x12, 30},         {0x50320006, "PAC/MISC.PAC", "DAT", 0x1C, 30},
      {0x50320007, "PAC/MISC.PAC", "DAT", 0x20, 36},      {0x50320008, "PAC/CH/CHETC.PAC", "DAT", 38, 32},
      {0x50320009, "PAC/CH/CHETC.PAC", "DAT", 38, 32},    {0x5032000A, "PAC/CH/CHETC.PAC", "DAT", 38, 32},
  };
  std::map<int, std::string> out;
  const Spec *s = nullptr;
  for (const auto &k : kSpecs)
    if (k.title == title)
      s = &k;
  if (!s)
    return out;
  const std::map<int, Bytes> recs = CharRecords(d, s->file, s->entry);
  for (const auto &[n, r] : recs) {
    std::string nm = CStr(r, s->at, s->len);
    while (!nm.empty() && nm.back() == ' ')
      nm.pop_back();
    while (!nm.empty() && nm.front() == ' ')
      nm.erase(nm.begin());
    const std::string l = Lower(nm);
    auto starts = [&](const char *w) { return l.rfind(w, 0) == 0; };
    auto digits_after = [&](size_t k) {
      while (k < l.size() && l[k] == ' ')
        ++k;
      return k < l.size() && std::all_of(l.begin() + std::ptrdiff_t(k), l.end(), [](char c) { return c >= '0' && c <= '9'; });
    };
    static const std::set<std::string> kJunk = {"0", "dummy", "average", "speedy", "wbm", "green", "red", "ojl", "ktm",
                                                "omp", "ms"};
    if (nm.empty() || kJunk.count(l) || (starts("edit") && digits_after(4)) || (starts("dlc") && digits_after(3)) ||
        starts("motion test") || starts("move set") || starts("moves set") || starts("move man") ||
        starts("moves man") || starts("unknown ") || (l.size() > 6 && l.find(" bra ") != std::string::npos))
      continue;
    if (std::any_of(nm.begin(), nm.end(), [](char c) { return uint8_t(c) < 0x20; }))
      continue;
    out[n] = nm;
  }
  return out;
}

// A model's character id -> its CHAR record number (-1 none): its hex digits read as decimal (HCTP 0x39 -> 39), the PS2
// 2009's the id as a number, JBI's the last two digits (model XYY: attire X of record YY).
inline int RecordNumber(uint32_t title, int cid) {
  if (title == 0x50320008)
    return cid;
  char b[16];
  snprintf(b, sizeof(b), "%x", cid);
  for (const char *p = b; *p; ++p)
    if (*p < '0' || *p > '9')
      return -1;
  const int n = atoi(b);
  return title == 0x50320001 ? n % 100 : n;
}

// The disc's superstars as the Mod Maker lists them: those with a name (staff, props, copies left out), each with its
// attires' models (JBI keeps one model per id: a superstar's models are the ids under his name), by name.
struct Superstar {
  std::string name;
  int cid = 0;                   // (its character id: the first model's for JBI)
  std::vector<uint32_t> models;  // (its attires, in order)
};
inline std::vector<Superstar> Roster(Game &g, uint32_t title, const std::map<int, std::string> &names) {
  std::vector<Superstar> out;
  std::map<std::string, size_t> by_name;
  for (const auto &[cid, ats] : g.Characters()) {
    const auto n = names.find(RecordNumber(title, cid));
    if (n == names.end())
      continue;
    if (g.kind() == Game::kJbi) {
      const auto [it, fresh] = by_name.emplace(detail::Lower(n->second), out.size());
      if (fresh)
        out.push_back({n->second, cid, {}});
      for (const auto &[at, mid] : ats)
        out[it->second].models.push_back(mid);
      continue;
    }
    Superstar s{n->second, cid, {}};
    for (const auto &[at, mid] : ats)
      s.models.push_back(mid);
    out.push_back(std::move(s));
  }
  std::stable_sort(out.begin(), out.end(), [](const Superstar &a, const Superstar &b) {
    return detail::Lower(a.name) < detail::Lower(b.name);
  });
  return out;
}

}  // namespace ps2_star
