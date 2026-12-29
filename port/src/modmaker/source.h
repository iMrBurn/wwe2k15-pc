// Another wrestling game the player owns: its folder or its disc image (Xbox 360 or PS2), read only. A PS2 disc is
// plain ISO 9660 (.iso, or a raw .bin of 2352-byte sectors). Xbox 360, after WWE '12 PC's
// launcher/game_disc.h (XDVDFS): the game partition at 0 (extracted), 0x2080000 (XGD3), 0xFD90000 (XGD2) or
// 0x18300000 (XGD1); its volume descriptor 32 sectors in ("MICROSOFT*XBOX*MEDIA", root sector, root size); directory
// entries {left u16, right u16, sector u32, size u32, attributes u8, name length u8, name}, 4-byte aligned, 0xFF
// padding to the end of a sector.
#pragma once

#include "mod_core.h"

namespace mm {

class Source {
 public:
  struct File {
    std::string path;  // "pac/menu/menu.pac"
    uint64_t at = 0;   // (disc image) where it starts in the image
    uint64_t size = 0;
  };

  enum class Console { kNone, k360, kPs2 };

  // A game folder, or a disc image. False when there is nothing to read.
  bool Open(const fs::path& p) {
    sector_ = 2048;
    skip_ = 0;
    console_ = Console::kNone;
    root_.clear();
    iso_.clear();
    files_.clear();
    std::error_code ec;
    if (fs::is_directory(p, ec)) {
      root_ = p;
      for (fs::recursive_directory_iterator it(p, fs::directory_options::skip_permission_denied, ec), end;
           !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec)) {
          const uint64_t size = it->file_size(ec);
          files_.push_back({U8(it->path().lexically_relative(p)), 0, ec ? 0 : size});
        }
    } else {
      std::ifstream f(p, std::ios::binary);
      for (const uint64_t part : {0ull, 0x2080000ull, 0xFD90000ull, 0x18300000ull}) {
        uint8_t vd[28] = {};
        if (!ReadAt(f, part + 32 * 2048, vd, sizeof(vd)) || std::memcmp(vd, "MICROSOFT*XBOX*MEDIA", 20) != 0) continue;
        iso_ = p;
        console_ = Console::k360;
        Walk(f, part, svrfmt::Le32(vd + 20), svrfmt::Le32(vd + 24), std::string(), 0);
        break;
      }
      if (iso_.empty()) Open9660(f, p);
    }
    std::sort(files_.begin(), files_.end(), [](const File& a, const File& b) { return a.path < b.path; });
    return !files_.empty();
  }

  const std::vector<File>& files() const { return files_; }

  Console console() const {
    if (console_ != Console::kNone) return console_;
    if (Find("default.xex")) return Console::k360;
    return Find("system.cnf") ? Console::kPs2 : Console::kNone;
  }

  // A file by its path, without case.
  const File* Find(const std::string& path) const {
    for (const File& f : files_)
      if (f.path.size() == path.size() && !_stricmp(f.path.c_str(), path.c_str())) return &f;
    return nullptr;
  }

  uint64_t SizeOf(const std::string& path) const {
    const File* f = Find(path);
    return f ? f->size : 0;
  }

  // `size` bytes of a file from `at`; false when the file ends before.
  bool ReadPart(const std::string& path, uint64_t at, size_t size, Bytes& out) const {
    out.clear();
    const File* file = Find(path);
    if (!file || size > (256u << 20) || at + size > file->size) return false;
    out.resize(size);
    std::ifstream f(iso_.empty() ? root_ / FromU8(file->path) : iso_, std::ios::binary);
    if (!f) return false;
    return iso_.empty() ? ReadAt(f, at, out.data(), size) : ReadData(f, file->at + at, out.data(), size);
  }

  // The files directly in a folder of the game.
  std::vector<std::string> List(const std::string& dir) const {
    std::vector<std::string> out;
    for (const File& f : files_)
      if (f.path.size() > dir.size() + 1 && f.path[dir.size()] == '/' &&
          !_strnicmp(f.path.c_str(), dir.c_str(), dir.size()) && f.path.find('/', dir.size() + 1) == std::string::npos)
        out.push_back(f.path.substr(dir.size() + 1));
    return out;
  }

  // The game's title id (Xbox 360: default.xex's execution info, optional header 0x40006); 0 without one. As WWE '12
  // PC's game_discs.h.
  uint32_t Title() const {
    const File* xex = Find("default.xex");
    Bytes x;
    if (!xex || !Read(*xex, x, 64u << 20) || x.size() < 24 || std::memcmp(x.data(), "XEX2", 4) != 0) return 0;
    auto be = [&](size_t o) { return o + 4 <= x.size() ? svrfmt::Be32(&x[o]) : 0u; };
    for (uint32_t k = 0, n = be(20); k < n && 24 + 8 * size_t(k) + 8 <= x.size(); ++k)
      if (be(24 + 8 * size_t(k)) == 0x40006) return be(size_t(be(28 + 8 * size_t(k))) + 12);
    return 0;
  }

  // A PS2 disc's serial ("SLES_123.45", from SYSTEM.CNF's BOOT2 line); "" without one.
  std::string Ps2Serial() const {
    const File* cnf = Find("system.cnf");
    Bytes c;
    if (!cnf || !Read(*cnf, c, 4096)) return {};
    const std::string s(c.begin(), c.end());
    size_t at = s.find("BOOT2");
    if (at == std::string::npos) return {};
    const size_t end = s.find(';', at);
    at = s.find_last_of("\\:/", end);
    return at == std::string::npos || end == std::string::npos ? std::string() : s.substr(at + 1, end - at - 1);
  }

  // The whole of a file, at most `limit` bytes.
  bool Read(const File& file, Bytes& out, uint64_t limit = 512ull << 20) const {
    out.clear();
    if (file.size > limit) return false;
    if (iso_.empty()) return ReadAll(root_ / FromU8(file.path), out);
    std::ifstream f(iso_, std::ios::binary);
    out.resize(size_t(file.size));
    return ReadData(f, file.at, out.data(), out.size());
  }

 private:
  static bool ReadAt(std::ifstream& f, uint64_t at, uint8_t* to, size_t n) {
    f.clear();
    f.seekg(std::streamoff(at));
    return !n || bool(f.read(reinterpret_cast<char*>(to), std::streamsize(n)));
  }

  // `at` counts the disc's 2048-byte sectors; a raw image keeps each inside 2352 bytes.
  bool ReadData(std::ifstream& f, uint64_t at, uint8_t* to, size_t n) const {
    if (sector_ == 2048) return ReadAt(f, at, to, n);
    while (n) {
      const size_t in = size_t(at % 2048), take = std::min(n, size_t(2048) - in);
      if (!ReadAt(f, at / 2048 * sector_ + skip_ + in, to, take)) return false;
      at += take;
      to += take;
      n -= take;
    }
    return true;
  }

  // ISO 9660: the volume descriptor is sector 16, its root directory record at byte 156.
  void Open9660(std::ifstream& f, const fs::path& p) {
    for (const auto& [sector, skip] : {std::pair<uint32_t, uint32_t>{2048, 0}, {2352, 16}, {2352, 24}}) {
      sector_ = sector;
      skip_ = skip;
      uint8_t vd[190] = {};
      if (!ReadData(f, 16 * 2048, vd, sizeof(vd)) || std::memcmp(vd, "\x01" "CD001", 6) != 0) continue;
      iso_ = p;
      Walk9660(f, svrfmt::Le32(vd + 158), svrfmt::Le32(vd + 166), std::string(), 0);
      return;
    }
  }

  void Walk9660(std::ifstream& f, uint32_t sector, uint32_t size, const std::string& dir, int depth) {
    if (depth > 16 || size > (64u << 20) || files_.size() > 200000) return;
    Bytes b(size);
    if (!ReadData(f, uint64_t(sector) * 2048, b.data(), b.size())) return;
    for (size_t o = 0; o < b.size();) {
      const size_t len = b[o];
      if (!len) {  // records don't cross sectors
        o = (o / 2048 + 1) * 2048;
        continue;
      }
      if (len < 34 || o + len > b.size() || o + 33 + b[o + 32] > b.size()) break;
      std::string name(reinterpret_cast<const char*>(&b[o + 33]), b[o + 32]);
      if (name.size() > 1 || (name[0] != 0 && name[0] != 1)) {  // (0 and 1: itself and its parent)
        name = name.substr(0, name.find(';'));
        const uint32_t at = svrfmt::Le32(&b[o + 2]), length = svrfmt::Le32(&b[o + 10]);
        if (b[o + 25] & 2) Walk9660(f, at, length, dir + name + "/", depth + 1);
        else files_.push_back({dir + name, uint64_t(at) * 2048, length});
      }
      o += len;
    }
  }

  void Walk(std::ifstream& f, uint64_t part, uint32_t sector, uint32_t size, const std::string& dir, int depth) {
    if (depth > 16 || size > (64u << 20) || files_.size() > 200000) return;
    Bytes b(size);
    if (!ReadAt(f, part + uint64_t(sector) * 2048, b.data(), b.size())) return;
    for (size_t o = 0; o + 14 <= b.size();) {
      if (b[o] == 0xFF && b[o + 1] == 0xFF) {  // padding: the rest of this sector is empty
        o = (o / 2048 + 1) * 2048;
        continue;
      }
      const size_t n = b[o + 13];
      if (!n || o + 14 + n > b.size()) break;
      const uint32_t at = svrfmt::Le32(&b[o + 4]), length = svrfmt::Le32(&b[o + 8]);
      const std::string path = dir + std::string(reinterpret_cast<const char*>(&b[o + 14]), n);
      if (b[o + 12] & 0x10) Walk(f, part, at, length, path + "/", depth + 1);
      else files_.push_back({path, part + uint64_t(at) * 2048, length});
      o += (14 + n + 3) & ~size_t(3);
    }
  }

  Console console_ = Console::kNone;
  uint32_t sector_ = 2048, skip_ = 0;
  fs::path root_, iso_;
  std::vector<File> files_;
};

}  // namespace mm
