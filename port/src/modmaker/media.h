// A superstar's media in the game's files (no UI): names, portraits, grid icon, crowd signs, entrance video.
// The pages of WWE '12 PC's Mod Maker (media_page.h, signs_page.h, media.h), themselves after Kaiko's, in 2K15's
// places. One number per superstar everywhere (John Cena: 139):
//   pac\string.pac  entry 500x, child 0      the names, text id 1000 + number
//   pac\menu\menuHD2.pac, menuSD2.pac        SFAG / SFBG / SFCG / NNNN: the portraits, 32-bit TGA
//   pac\menu\menuHD.pac, menuSD.pac          MENU / SSFD: the grid icon, a DDS per number
//   pac\audience.pac  AUDE / BORD            crowd signs, child id number x 100 + k, a list of one DDS
//   movies\titantron\ent_NNNN_k_0.bk2        entrance videos (Bink 2)
// A changed entry may not grow (mod_core.h), so a picture that does not fit is made a little simpler until it does.
#pragma once

#include <functional>
#include <memory>

#include "mod_core.h"

namespace media {

namespace fs = std::filesystem;
using svrfmt::Bytes;

struct Star {
  int number = 0;
  std::string name;
};

// An archive as the game would read it now (mods\ first).
struct Pac {
  std::string path;
  Bytes file;
  std::unique_ptr<svrfmt::Archive> archive;
  explicit operator bool() const { return archive != nullptr; }
};

inline Pac Open(const fs::path& game, const fs::path& mods, const std::string& pac) {
  Pac p;
  p.path = pac;
  auto a = std::make_unique<svrfmt::Archive>();
  if (mm::ReadAll(mm::Current(game, mods, pac), p.file) && svrfmt::ArchiveOpen(p.file, *a, nullptr))
    p.archive = std::move(a);
  return p;
}

// The child indices of a node, as mm::Change names it: "" if there is none.
inline std::string TopEntry(Pac& p, const std::string& group, const std::string& name) {
  if (!p) return {};
  auto& kids = p.archive->root.kids;
  for (size_t i = 0; i < kids.size(); ++i)
    if (kids[i].group.compare(0, group.size(), group) == 0 && kids[i].name == name) return std::to_string(i);
  return {};
}

// The children of the only PACH inside a top entry (MENU / SSFD, AUDE / BORD): id -> node path.
inline std::map<uint32_t, std::string> IdList(Pac& p, const std::string& group, const std::string& name) {
  std::map<uint32_t, std::string> out;
  const std::string top = TopEntry(p, group, name);
  if (top.empty()) return out;
  const std::string list = top + "/0";
  svrfmt::ArcNode* n = mm::Find(*p.archive, list);
  if (!n || (!n->parsed && !svrfmt::ArchiveExpand(*n))) return out;
  for (size_t i = 0; i < n->kids.size(); ++i) out[n->kids[i].id] = list + "/" + std::to_string(i);
  return out;
}

inline Bytes NodeData(Pac& p, const std::string& node) {
  svrfmt::ArcNode* n = p ? mm::Find(*p.archive, node) : nullptr;
  return n ? svrfmt::ArchiveData(*n) : Bytes{};
}

inline std::vector<Star> Roster(const fs::path& game) {
  std::vector<Star> out;
  Pac p = Open(game, fs::path(), "pac/string.pac");
  if (!p) return out;
  auto& kids = p.archive->root.kids;
  for (size_t i = 0; i < kids.size() && out.empty(); ++i) {
    if (kids[i].name.compare(0, 3, "500") != 0) continue;
    const Bytes t = NodeData(p, std::to_string(i) + "/0");
    if (t.size() < 8) continue;
    const size_t count = svrfmt::Le32(&t[4]);
    for (size_t k = 0; k < count && 8 + 12 * (k + 1) <= t.size(); ++k) {
      const size_t at = svrfmt::Le32(&t[8 + 12 * k]), length = svrfmt::Le32(&t[12 + 12 * k]);
      const uint32_t id = svrfmt::Le32(&t[16 + 12 * k]);
      if (id < 1100 || id >= 2000 || at + length > t.size()) continue;
      std::string name(reinterpret_cast<const char*>(&t[at]), length);
      name.resize(std::strlen(name.c_str()));
      if (!name.empty()) out.push_back({int(id - 1000), name});
    }
  }
  std::sort(out.begin(), out.end(), [](const Star& a, const Star& b) { return a.name < b.name; });
  return out;
}

// ---------------------------------------------------------------- pictures

// Uncompressed true-colour TGA, 24 or 32 bits.
inline bool TgaDecode(const Bytes& b, svrfmt::Image& img) {
  if (b.size() < 18 || b[1] != 0 || b[2] != 2 || (b[16] != 24 && b[16] != 32)) return false;
  const int w = svrfmt::Le16(&b[12]), h = svrfmt::Le16(&b[14]);
  const size_t bpp = b[16] / 8, at = 18 + size_t(b[0]);
  if (!w || !h || at + size_t(w) * h * bpp > b.size()) return false;
  img.w = w;
  img.h = h;
  img.rgba.resize(size_t(w) * h * 4);
  for (int y = 0; y < h; ++y) {
    const uint8_t* s = &b[at + size_t(b[17] & 0x20 ? y : h - 1 - y) * w * bpp];
    uint8_t* d = &img.rgba[size_t(y) * w * 4];
    for (int x = 0; x < w; ++x, s += bpp, d += 4) {
      d[0] = s[2];
      d[1] = s[1];
      d[2] = s[0];
      d[3] = bpp == 4 ? s[3] : 255;
    }
  }
  return true;
}

// The pixels written into a copy of the original (its header and footer kept). Same size only.
inline bool TgaPut(const Bytes& original, const svrfmt::Image& img, Bytes& out) {
  if (original.size() < 18 || original[2] != 2 || original[16] != 32) return false;
  const int w = svrfmt::Le16(&original[12]), h = svrfmt::Le16(&original[14]);
  const size_t at = 18 + size_t(original[0]);
  if (img.w != w || img.h != h || at + size_t(w) * h * 4 > original.size()) return false;
  out = original;
  for (int y = 0; y < h; ++y) {
    uint8_t* d = &out[at + size_t(original[17] & 0x20 ? y : h - 1 - y) * w * 4];
    const uint8_t* s = &img.rgba[size_t(y) * w * 4];
    for (int x = 0; x < w; ++x, s += 4, d += 4) {
      d[0] = s[2];
      d[1] = s[1];
      d[2] = s[0];
      d[3] = s[3];
    }
  }
  return true;
}

// Any picture brought to w x h: whole and centred (`keep_shape`, standing on the bottom edge, transparent around),
// or stretched over it.
inline svrfmt::Image Frame(svrfmt::Image src, int w, int h, bool keep_shape) {
  int nw = w, nh = h;
  if (keep_shape) {
    const double k = std::min(double(w) / src.w, double(h) / src.h);
    nw = std::max(1, int(src.w * k + 0.5));
    nh = std::max(1, int(src.h * k + 0.5));
  }
  while (src.w >= nw * 2 && src.h >= nh * 2) src = svrfmt::Resize(src, src.w / 2, src.h / 2);  // (no aliasing)
  if (src.w != nw || src.h != nh) src = svrfmt::Resize(src, nw, nh);
  svrfmt::Image out;
  out.w = w;
  out.h = h;
  out.rgba.assign(size_t(w) * h * 4, 0);
  const int x0 = (w - nw) / 2, y0 = h - nh;
  for (int y = 0; y < nh; ++y)
    std::copy_n(&src.rgba[size_t(y) * nw * 4], size_t(nw) * 4, &out.rgba[(size_t(y0 + y) * w + x0) * 4]);
  return out;
}

// Level 0: as given. 1-4: fewer shades. 5, 6: also coarser. Each step packs smaller.
inline constexpr int kLevels = 7;
inline svrfmt::Image Simpler(svrfmt::Image img, int level) {
  if (level >= 5) {
    const int step = level == 5 ? 2 : 4;
    for (int y = 0; y < img.h; ++y)
      for (int x = 0; x < img.w; ++x)
        std::copy_n(&img.rgba[(size_t(y - y % step) * img.w + size_t(x - x % step)) * 4], 4,
                    &img.rgba[(size_t(y) * img.w + x) * 4]);
  }
  const int drop = std::min(level, 4);
  if (drop)
    for (size_t i = 0; i < img.rgba.size(); ++i) {
      const int v = img.rgba[i];
      if (v != 255) img.rgba[i] = uint8_t(std::min(255, (v >> drop << drop) + (v ? 1 << (drop - 1) : 0)));
    }
  return img;
}

// Adds `change` (its data made by `make` at the lowest level that fits) to `changes`. The level used, or why it
// can't be. `changes` may hold other archives' changes too.
inline int Fit(const Pac& p, std::vector<mm::Change>& changes, mm::Change change,
               const std::function<bool(int, Bytes&)>& make, std::string& why) {
  std::vector<mm::Change> here;
  for (const auto& c : changes)
    if (c.pac == p.path && !(c.node == change.node && c.picture == change.picture)) here.push_back(c);
  for (int level = 0; level < kLevels; ++level) {
    if (!make(level, change.data)) {
      why = change.label + ": unexpected picture format in the game's file";
      return -1;
    }
    std::vector<mm::Change> attempt = here;
    attempt.push_back(change);
    Bytes out;
    why = mm::Build(p.file, attempt, out);
    if (!why.empty()) continue;
    changes.erase(std::remove_if(changes.begin(), changes.end(), [&](const mm::Change& c) {
                    return c.pac == change.pac && c.node == change.node && c.picture == change.picture;
                  }),
                  changes.end());
    changes.push_back(std::move(change));
    return level;
  }
  return -1;
}

inline std::string Number(int number) {
  char s[16];
  std::snprintf(s, sizeof(s), "%04d", number);
  return s;
}

struct Result {
  int done = 0;       // entries changed
  int simplified = 0; // of which the picture had to be made simpler
  std::string error;  // the last refusal
};

inline void Count(Result& r, int level, const std::string& why) {
  if (level < 0) r.error = why;
  else {
    ++r.done;
    r.simplified += level > 0;
  }
}

inline const char* const kPortraits[3] = {"SFAG", "SFBG", "SFCG"};
inline const char* const kPortraitPacs[2] = {"pac/menu/menuHD2.pac", "pac/menu/menuSD2.pac"};

// One portrait (0-2), HD and SD.
inline Result SetPortrait(const fs::path& game, const fs::path& mods, int number, int which,
                          const svrfmt::Image& picture, std::vector<mm::Change>& changes) {
  Result r;
  for (const char* path : kPortraitPacs) {
    Pac p = Open(game, mods, path);
    const std::string node = TopEntry(p, kPortraits[which], Number(number));
    if (node.empty()) continue;
    const Bytes original = NodeData(p, node);
    svrfmt::Image was;
    if (!TgaDecode(original, was)) {
      r.error = "unexpected portrait format";
      continue;
    }
    svrfmt::Image framed = Frame(picture, was.w, was.h, true);
    // Transparent pixels get the colour the game's own have there: they pack to almost nothing.
    for (size_t i = 0; i < was.rgba.size(); i += 4)
      if (!was.rgba[i + 3]) {
        for (size_t k = 0; k < framed.rgba.size(); k += 4)
          if (!framed.rgba[k + 3]) std::copy_n(&was.rgba[i], 3, &framed.rgba[k]);
        break;
      }
    std::string why;
    const int level = Fit(p, changes, {path, node, mm::Label(*mm::Find(*p.archive, node)), -1, {}},
                          [&](int l, Bytes& out) { return TgaPut(original, Simpler(framed, l), out); }, why);
    Count(r, level, why);
  }
  if (!r.done && r.error.empty()) r.error = "this superstar has no such portrait";
  return r;
}

// A DDS of the original's size and format from `img` (its header kept).
inline bool DdsPut(const Bytes& original, const svrfmt::Image& img, Bytes& out) {
  svrfmt::DdsInfo info;
  if (!svrfmt::DdsInfoOf(original, info) || info.format == svrfmt::DxtFormat::kUnknown) return false;
  const Bytes made = svrfmt::DdsEncode(img, info.format, info.mips > 1);
  if (made.size() < 128 || original.size() < 128) return false;
  out = original;
  std::copy_n(made.begin() + 128, std::min(original.size(), made.size()) - 128, out.begin() + 128);
  return true;
}

// The grid icon, in menuHD and menuSD.
inline Result SetIcon(const fs::path& game, const fs::path& mods, int number, const svrfmt::Image& picture,
                      std::vector<mm::Change>& changes) {
  Result r;
  for (const char* path : {"pac/menu/menuHD.pac", "pac/menu/menuSD.pac"}) {
    Pac p = Open(game, mods, path);
    const auto list = IdList(p, "MENU", "SSFD");
    const auto at = list.find(uint32_t(number));
    if (at == list.end()) continue;
    const Bytes original = NodeData(p, at->second);
    svrfmt::DdsInfo info;
    if (!svrfmt::DdsInfoOf(original, info)) continue;
    const svrfmt::Image framed = Frame(picture, info.w, info.h, true);
    std::string why;
    const int level = Fit(p, changes, {path, at->second, mm::Label(*mm::Find(*p.archive, at->second)), -1, {}},
                          [&](int l, Bytes& out) { return DdsPut(original, Simpler(framed, l), out); }, why);
    Count(r, level, why);
  }
  if (!r.done && r.error.empty()) r.error = "this superstar has no grid icon";
  return r;
}

// The superstar's signs: child id -> node path.
inline std::map<uint32_t, std::string> Signs(Pac& audience, int number) {
  std::map<uint32_t, std::string> out;
  for (const auto& [id, node] : IdList(audience, "AUDE", "BORD"))
    if (id / 100 == uint32_t(number)) out[id] = node;
  return out;
}

inline Bytes SignPicture(Pac& audience, const std::string& node) {
  std::vector<svrfmt::BundleTexture> list;
  return svrfmt::BundleRead(NodeData(audience, node), list) && !list.empty() ? list[0].data : Bytes{};
}

// The signs share one entry of audience.pac, with hardly any room: a detailed picture gets simplified.
inline Result SetSign(const fs::path& game, const fs::path& mods, const std::string& node, const svrfmt::Image& picture,
                      std::vector<mm::Change>& changes) {
  Result r;
  Pac p = Open(game, mods, "pac/audience.pac");
  const Bytes original = SignPicture(p, node);
  svrfmt::DdsInfo info;
  if (!svrfmt::DdsInfoOf(original, info)) {
    r.error = "sign not found";
    return r;
  }
  const svrfmt::Image framed = Frame(picture, info.w, info.h, false);
  std::string why;
  const int level = Fit(p, changes, {p.path, node, mm::Label(*mm::Find(*p.archive, node)), 0, {}},
                        [&](int l, Bytes& out) { return DdsPut(original, Simpler(framed, l), out); }, why);
  Count(r, level, why);
  return r;
}

// ---------------------------------------------------------------- the game's other pictures, by name
// A screen's pictures are a texture list inside an entry, and most entries exist once per language (groups MLYE, MLYF,
// MLYG, MLYI, MLYS) and in an HD and an SD archive. A picture is named by (archive, entry, texture), and a change goes
// to every copy. Main menu superstar: MnLayHD "EM00", the_rock01 / the_rock02; show logos: "UMTX" brandlogo_*.

// The texture lists of a top entry: (node path, list).
inline std::vector<std::pair<std::string, std::vector<svrfmt::BundleTexture>>> Lists(Pac& p, size_t top) {
  std::vector<std::pair<std::string, std::vector<svrfmt::BundleTexture>>> out;
  std::function<void(svrfmt::ArcNode&, const std::string&, int)> walk = [&](svrfmt::ArcNode& n, const std::string& path,
                                                                           int depth) {
    if (depth < 5 && (n.parsed || svrfmt::ArchiveExpand(n))) {
      for (size_t k = 0; k < n.kids.size(); ++k) walk(n.kids[k], path + "/" + std::to_string(k), depth + 1);
      return;
    }
    if (svrfmt::ArchiveKindOf(n) != "textures") return;
    std::vector<svrfmt::BundleTexture> list;
    if (svrfmt::BundleRead(svrfmt::ArchiveData(n), list)) out.push_back({path, std::move(list)});
  };
  if (p && top < p.archive->root.kids.size()) walk(p.archive->root.kids[top], std::to_string(top), 0);
  return out;
}

// The SD archive beside an HD one ("" if the name has no HD).
inline std::string SdOf(const std::string& pac) {
  const size_t at = pac.rfind("HD");
  return at == std::string::npos ? std::string() : pac.substr(0, at) + "SD" + pac.substr(at + 2);
}

// Keeps a cut-out cut out: a picture with see-through parts keeps the new one's shape, a full one is filled.
inline bool CutOut(const svrfmt::Image& img) {
  size_t clear = 0;
  for (size_t i = 3; i < img.rgba.size(); i += 4) clear += img.rgba[i] < 32;
  return clear * 8 > img.rgba.size() / 4;
}

inline Result SetNamed(const fs::path& game, const fs::path& mods, const std::string& hd, const std::string& entry,
                       const std::string& texture, const svrfmt::Image& picture, std::vector<mm::Change>& changes) {
  Result r;
  for (const std::string& path : {hd, SdOf(hd)}) {
    if (path.empty()) continue;
    Pac p = Open(game, mods, path);
    if (!p) continue;
    for (size_t top = 0; top < p.archive->root.kids.size(); ++top) {
      if (p.archive->root.kids[top].name != entry) continue;
      for (const auto& [node, list] : Lists(p, top))
        for (size_t i = 0; i < list.size(); ++i) {
          if (list[i].name != texture) continue;
          const Bytes original = list[i].data;
          svrfmt::Image was;
          if (!svrfmt::DdsDecode(original, was)) {
            r.error = texture + ": this texture format is not handled yet";
            continue;
          }
          const svrfmt::Image framed = Frame(picture, was.w, was.h, CutOut(was));
          std::string why;
          const int level =
              Fit(p, changes, {path, node, mm::Label(*mm::Find(*p.archive, node)), int(i), {}},
                  [&](int l, Bytes& out) { return DdsPut(original, Simpler(framed, l), out); }, why);
          Count(r, level, why);
        }
    }
  }
  if (!r.done && r.error.empty()) r.error = texture + ": not found";
  return r;
}

// ---------------------------------------------------------------- entrance videos

// The superstar's videos in the game, as paths under the game folder ("movies/titantron/ent_0139_0_0.bk2").
inline std::vector<std::string> Videos(const fs::path& game, int number) {
  std::vector<std::string> out;
  const std::string start = "ent_" + Number(number) + "_";
  std::error_code ec;
  for (fs::directory_iterator it(game / L"movies" / L"titantron", ec), end; !ec && it != end; it.increment(ec)) {
    const std::string name = mm::U8(it->path().filename());
    if (name.compare(0, start.size(), start) == 0) out.push_back("movies/titantron/" + name);
  }
  std::sort(out.begin(), out.end());
  return out;
}

struct VideoInfo {
  uint32_t width = 0, height = 0, frames = 0;
};

// A Bink 2 file's header ("KB2" + revision, size, frames, largest frame, frames, width, height).
inline bool ReadVideo(const Bytes& b, VideoInfo& v) {
  if (b.size() < 44 || std::memcmp(b.data(), "KB2", 3) != 0) return false;
  v.frames = svrfmt::Le32(&b[8]);
  v.width = svrfmt::Le32(&b[20]);
  v.height = svrfmt::Le32(&b[24]);
  return true;
}

}  // namespace media
