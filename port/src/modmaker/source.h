// Another wrestling game the player owns: its folder or its Xbox 360 disc image, read only. After WWE '12 PC's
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

  // A game folder, or a .iso. False when there is nothing to read.
  bool Open(const fs::path& p) {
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
        Walk(f, part, svrfmt::Le32(vd + 20), svrfmt::Le32(vd + 24), std::string(), 0);
        break;
      }
    }
    std::sort(files_.begin(), files_.end(), [](const File& a, const File& b) { return a.path < b.path; });
    return !files_.empty();
  }

  const std::vector<File>& files() const { return files_; }

  // The whole of a file, at most `limit` bytes.
  bool Read(const File& file, Bytes& out, uint64_t limit = 512ull << 20) const {
    out.clear();
    if (file.size > limit) return false;
    if (iso_.empty()) return ReadAll(root_ / FromU8(file.path), out);
    std::ifstream f(iso_, std::ios::binary);
    out.resize(size_t(file.size));
    return ReadAt(f, file.at, out.data(), out.size());
  }

 private:
  static bool ReadAt(std::ifstream& f, uint64_t at, uint8_t* to, size_t n) {
    f.clear();
    f.seekg(std::streamoff(at));
    return !n || bool(f.read(reinterpret_cast<char*>(to), std::streamsize(n)));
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

  fs::path root_, iso_;
  std::vector<File> files_;
};

}  // namespace mm
