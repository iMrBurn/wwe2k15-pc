// Save slots, save export / import (.zip) and Xbox 360 save import for the SAVES page.
//
// A slot is <user data>\slots\NN\ holding a copy of the profile folder(s) plus slot.txt (the date it was
// written). An export is a plain .zip (stored entries) of the profile folder(s), so players can share or
// keep it anywhere. An Xbox 360 save is an STFS package (CON) of title 545408B6, content type "saved
// game"; it is unpacked the way the runtime lays saves out:
//   <user data>\<XUID>\545408B6\00000001\<name>\...
//   <user data>\<XUID>\545408B6\Headers\00000001\<name>.header
// Every operation that replaces the current save first makes a backup (saves.h). Nothing is written before
// the whole input has been read and checked.
#pragma once

#include <cctype>
#include <cstring>
#include <cwctype>
#include <fstream>

#include "inflate.h"
#include "saves.h"
#include "stfs.h"

namespace saves {

constexpr int kSlots = 10;
constexpr uint32_t kSaveTitleId = 0x545408B6;
constexpr uint32_t kContentSavedGame = 1;
// The runtime's fixed local profile: used when no profile folder exists yet.
inline const wchar_t* const kDefaultProfile = L"B13EBABEBABEBABE";

// ---- Small helpers ----

// UTF-8 <-> path (the launcher is built without char8_t, so no u8string).
inline std::string PathUtf8(const fs::path& p) {
  const std::wstring w = p.generic_wstring();
  std::string out(WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr), '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), out.data(), int(out.size()), nullptr, nullptr);
  return out;
}
inline fs::path Utf8Path(const std::string& s) {
  std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), int(w.size()));
  return fs::path(w);
}

inline fs::path CurrentProfile(const fs::path& user_data) {
  for (const auto& p : ProfileFolders(user_data)) return p;
  return user_data / kDefaultProfile;
}

inline bool ReadFile(const fs::path& p, std::vector<uint8_t>& out, uint64_t limit = 256ull << 20) {
  std::error_code ec;
  const uint64_t size = fs::file_size(p, ec);
  if (ec || size > limit) return false;
  std::ifstream in(p, std::ios::binary);
  if (!in) return false;
  out.resize(size_t(size));
  if (size) in.read(reinterpret_cast<char*>(out.data()), std::streamsize(size));
  return bool(in) || size == 0;
}

inline bool WriteFile(const fs::path& p, const std::vector<uint8_t>& data) {
  std::error_code ec;
  fs::create_directories(p.parent_path(), ec);
  std::ofstream out(p, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  if (!data.empty()) out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
  out.close();
  return !out.fail();
}

// ---- Slots ----

struct Slot {
  bool used = false;
  std::string when;  // yyyy-mm-dd hh:mm
  uint64_t bytes = 0;
};

inline fs::path SlotFolder(const fs::path& user_data, int n) {
  wchar_t name[8];
  swprintf_s(name, L"%02d", n);
  return user_data / L"slots" / name;
}

inline Slot ReadSlot(const fs::path& user_data, int n) {
  Slot s;
  const fs::path dir = SlotFolder(user_data, n);
  if (!HasSaves(dir)) return s;
  s.used = true;
  std::ifstream in(dir / L"slot.txt");
  std::getline(in, s.when);
  for (const auto& p : ProfileFolders(dir)) s.bytes += FolderSize(p);
  return s;
}

// Moves `fresh` to `target`; the folder that was there is only deleted once that worked.
inline bool SwapFolder(const fs::path& fresh, const fs::path& target, std::string& error) {
  std::error_code ec;
  const fs::path old = target.wstring() + L".old";
  fs::remove_all(old, ec);
  if (fs::exists(target, ec)) {
    fs::rename(target, old, ec);
    if (ec) { error = ec.message(); return false; }
  }
  fs::rename(fresh, target, ec);
  if (ec) {
    error = ec.message();
    fs::rename(old, target, ec);
    return false;
  }
  fs::remove_all(old, ec);
  return true;
}

inline bool SaveToSlot(const fs::path& user_data, int n, std::string& error) {
  if (!HasSaves(user_data)) { error = "empty"; return false; }
  const fs::path dir = SlotFolder(user_data, n);
  const fs::path tmp = dir.wstring() + L".new";
  std::error_code ec;
  fs::remove_all(tmp, ec);
  if (!CopyProfiles(user_data, tmp, error)) { fs::remove_all(tmp, ec); return false; }
  std::string when = Timestamp();  // yyyy-mm-dd_hh-mm-ss
  when = when.substr(0, 10) + " " + when.substr(11, 2) + ":" + when.substr(14, 2);
  std::ofstream(tmp / L"slot.txt") << when << "\n";
  return SwapFolder(tmp, dir, error);
}

inline bool LoadSlot(const fs::path& user_data, int n, std::string& error) {
  return ReplaceCurrent(user_data, SlotFolder(user_data, n), error);
}

inline bool DeleteSlot(const fs::path& user_data, int n) {
  std::error_code ec;
  fs::remove_all(SlotFolder(user_data, n), ec);
  return !ec;
}

// ---- Export / import as .zip ----

inline uint32_t ZipCrc(const std::vector<uint8_t>& data) {
  static const auto table = [] {
    std::vector<uint32_t> t(256);
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      t[i] = c;
    }
    return t;
  }();
  uint32_t crc = 0xFFFFFFFFu;
  for (const uint8_t b : data) crc = table[(crc ^ b) & 0xFF] ^ (crc >> 8);
  return crc ^ 0xFFFFFFFFu;
}

inline void Put16(std::vector<uint8_t>& o, uint32_t v) { o.push_back(uint8_t(v)); o.push_back(uint8_t(v >> 8)); }
inline void Put32(std::vector<uint8_t>& o, uint32_t v) { Put16(o, v & 0xFFFF); Put16(o, v >> 16); }
inline uint16_t Get16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
inline uint32_t Get32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (uint32_t(p[3]) << 24); }

// Writes the profile folders of `from` into a .zip (stored).
inline bool ExportZip(const fs::path& from, const fs::path& zip, std::string& error) {
  if (!HasSaves(from)) { error = "empty"; return false; }
  std::vector<uint8_t> out, dir;
  uint32_t count = 0;
  std::error_code ec;
  for (const auto& profile : ProfileFolders(from)) {
    for (const auto& e : fs::recursive_directory_iterator(profile, ec)) {
      if (!e.is_regular_file(ec)) continue;
      std::vector<uint8_t> data;
      if (!ReadFile(e.path(), data)) { error = "read"; return false; }
      const std::string name = PathUtf8(fs::relative(e.path(), from, ec));
      const uint32_t crc = ZipCrc(data), size = uint32_t(data.size()), at = uint32_t(out.size());
      Put32(out, 0x04034b50); Put16(out, 20); Put16(out, 0x0800); Put16(out, 0); Put32(out, 0);
      Put32(out, crc); Put32(out, size); Put32(out, size); Put16(out, uint32_t(name.size())); Put16(out, 0);
      out.insert(out.end(), name.begin(), name.end());
      out.insert(out.end(), data.begin(), data.end());
      Put32(dir, 0x02014b50); Put16(dir, 20); Put16(dir, 20); Put16(dir, 0x0800); Put16(dir, 0); Put32(dir, 0);
      Put32(dir, crc); Put32(dir, size); Put32(dir, size); Put16(dir, uint32_t(name.size())); Put16(dir, 0);
      Put16(dir, 0); Put16(dir, 0); Put16(dir, 0); Put32(dir, 0); Put32(dir, at);
      dir.insert(dir.end(), name.begin(), name.end());
      ++count;
    }
  }
  if (!count) { error = "empty"; return false; }
  const uint32_t cd = uint32_t(out.size());
  out.insert(out.end(), dir.begin(), dir.end());
  Put32(out, 0x06054b50); Put16(out, 0); Put16(out, 0); Put16(out, count); Put16(out, count);
  Put32(out, uint32_t(dir.size())); Put32(out, cd); Put16(out, 0);
  const fs::path tmp = zip.wstring() + L".tmp";
  if (!WriteFile(tmp, out)) { error = "write"; fs::remove(tmp, ec); return false; }
  fs::rename(tmp, zip, ec);
  if (ec) { error = ec.message(); fs::remove(tmp, ec); return false; }
  return true;
}

inline bool IsHexProfile(const std::string& s) {
  return s.size() == 16 && s != "0000000000000000" &&
         std::all_of(s.begin(), s.end(), [](unsigned char c) { return isxdigit(c) != 0; });
}

// Reads a .zip made by ExportZip (or re-packed with any zip tool) and replaces the current save with it.
// Only "<profile>/545408B6/..." entries are taken, and they go to this PC's profile.
inline bool ImportZip(const fs::path& user_data, const fs::path& zip, std::string& error) {
  std::vector<uint8_t> z;
  if (!ReadFile(zip, z) || z.size() < 22) { error = "read"; return false; }
  size_t eocd = z.size() - 22;
  while (eocd > 0 && Get32(&z[eocd]) != 0x06054b50) --eocd;
  if (Get32(&z[eocd]) != 0x06054b50) { error = "format"; return false; }
  const uint16_t entries = Get16(&z[eocd + 10]);
  size_t cd = Get32(&z[eocd + 16]);
  std::vector<std::pair<std::string, std::vector<uint8_t>>> files;  // path below the profile folder
  uint64_t total = 0;
  for (uint16_t i = 0; i < entries; ++i) {
    if (cd + 46 > z.size() || Get32(&z[cd]) != 0x02014b50) { error = "format"; return false; }
    const uint16_t method = Get16(&z[cd + 10]);
    const uint32_t crc = Get32(&z[cd + 16]), csize = Get32(&z[cd + 20]), usize = Get32(&z[cd + 24]);
    const uint16_t nlen = Get16(&z[cd + 28]), xlen = Get16(&z[cd + 30]), clen = Get16(&z[cd + 32]);
    const uint32_t local = Get32(&z[cd + 42]);
    if (cd + 46 + nlen > z.size()) { error = "format"; return false; }
    std::string name(reinterpret_cast<const char*>(&z[cd + 46]), nlen);
    cd += 46 + size_t(nlen) + xlen + clen;
    std::replace(name.begin(), name.end(), '\\', '/');
    if (name.empty() || name.back() == '/') continue;
    // A zip made by re-packing the folder may have an extra top folder: look for the profile part.
    size_t at = 0;
    for (;;) {
      const size_t slash = name.find('/', at);
      if (slash == std::string::npos) { at = std::string::npos; break; }
      if (IsHexProfile(name.substr(at, slash - at)) && name.compare(slash + 1, 9, "545408B6/") == 0) {
        at = slash + 1;
        break;
      }
      at = slash + 1;
    }
    if (at == std::string::npos) continue;
    const std::string rel = name.substr(at);
    if (rel.find("..") != std::string::npos || rel.find(':') != std::string::npos) { error = "format"; return false; }
    total += usize;
    if (total > (256ull << 20) || local + 30ull > z.size()) { error = "format"; return false; }
    const size_t data = local + 30 + size_t(Get16(&z[local + 26])) + Get16(&z[local + 28]);
    if (data + csize > z.size()) { error = "format"; return false; }
    std::vector<uint8_t> bytes;
    if (method == 0) bytes.assign(z.begin() + data, z.begin() + data + csize);
    else if (method == 8 && Inflater::Inflate(&z[data], csize, bytes)) {}
    else { error = "format"; return false; }
    if (bytes.size() != usize || ZipCrc(bytes) != crc) { error = "format"; return false; }
    files.emplace_back(rel, std::move(bytes));
  }
  // Headers alone would replace the save with nothing.
  if (std::none_of(files.begin(), files.end(), [](const auto& f) {
        return f.first.rfind("545408B6/00000001/", 0) == 0 && !f.second.empty();
      })) {
    error = "nosave";
    return false;
  }
  std::error_code ec;
  const fs::path stage = user_data / L"slots" / L"import.tmp";
  fs::remove_all(stage, ec);
  const fs::path profile = stage / CurrentProfile(user_data).filename();
  for (const auto& [rel, bytes] : files) {
    const fs::path dst = profile / Utf8Path(rel);
    if (!WriteFile(dst, bytes)) { error = "write"; fs::remove_all(stage, ec); return false; }
  }
  const bool ok = ReplaceCurrent(user_data, stage, error);
  fs::remove_all(stage, ec);
  return ok;
}

// ---- Xbox 360 save packages ----

struct XboxSave {
  fs::path file;
  std::string name;  // content name the game will see
};

inline bool EqualsNoCase(const std::string& a, const char* b) {
  if (a.size() != strlen(b)) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (tolower(static_cast<unsigned char>(a[i])) != tolower(static_cast<unsigned char>(b[i]))) return false;
  return true;
}

// True when the file is a WWE 2K15 saved-game package. `wrong_game` is set for a save of another title.
inline bool ProbeXboxSave(const fs::path& file, XboxSave& out, bool* wrong_game = nullptr) {
  stfs::Package pkg;
  if (!pkg.Open(file)) return false;
  if (pkg.content_type != kContentSavedGame) return false;
  if (pkg.title_id != kSaveTitleId) {
    if (wrong_game) *wrong_game = true;
    return false;
  }
  out.file = file;
  // The game asks for its content by name: a package holding SaveData.dat is the main save, whatever the
  // player renamed the file to.
  out.name.clear();
  for (const auto& e : pkg.entries)
    if (!e.directory && EqualsNoCase(e.name, "SaveData.dat")) out.name = "SaveData.dat";
  // A name that is only dots would leave the save folder.
  auto only_dots = [](const std::string& n) { return n.find_first_not_of(". ") == std::string::npos; };
  if (out.name.empty()) {
    for (const wchar_t c : file.filename().wstring()) out.name += (c < 0x80 && c >= 0x20) ? char(c) : '_';
    if (out.name.size() > 42) out.name.resize(42);
    if (only_dots(out.name)) out.name = "SaveData.dat";
  }
  return true;
}

// Looks for saves in a file or a folder (copied from the console's storage, for example).
inline std::vector<XboxSave> FindXboxSaves(const fs::path& path, bool* wrong_game) {
  std::vector<XboxSave> out;
  std::error_code ec;
  XboxSave s;
  if (fs::is_regular_file(path, ec)) {
    if (ProbeXboxSave(path, s, wrong_game)) out.push_back(s);
    return out;
  }
  int looked = 0;
  for (auto it = fs::recursive_directory_iterator(path, fs::directory_options::skip_permission_denied, ec);
       !ec && it != fs::recursive_directory_iterator() && looked < 5000; it.increment(ec)) {
    if (!it->is_regular_file(ec) || it->file_size(ec) < 0x1000 || it->file_size(ec) > (256ull << 20)) continue;
    ++looked;
    if (ProbeXboxSave(it->path(), s, wrong_game)) out.push_back(s);
  }
  return out;
}

// The 0x148-byte XCONTENT_AGGREGATE_DATA the runtime keeps beside each content folder (big-endian).
inline std::vector<uint8_t> ContentHeader(const std::string& name) {
  std::vector<uint8_t> h(0x148, 0);
  auto be32 = [&](size_t at, uint32_t v) {
    h[at] = uint8_t(v >> 24); h[at + 1] = uint8_t(v >> 16); h[at + 2] = uint8_t(v >> 8); h[at + 3] = uint8_t(v);
  };
  be32(0x000, 1);                  // device: hard disk
  be32(0x004, kContentSavedGame);  // content type
  const char* display = "WWE 2K15";
  for (size_t i = 0; display[i]; ++i) h[0x008 + i * 2 + 1] = uint8_t(display[i]);
  for (size_t i = 0; i < name.size() && i < 42; ++i) h[0x108 + i] = uint8_t(name[i]);
  be32(0x140, kSaveTitleId);
  return h;
}

// Installs the packages found by FindXboxSaves. A package of the same name as an existing save replaces it,
// other saves stay. Everything is unpacked aside first; the current save is backed up before anything moves.
inline bool InstallXboxSaves(const fs::path& user_data, const std::vector<XboxSave>& list, std::string& error) {
  if (list.empty()) { error = "nosave"; return false; }
  // A folder of console backups often holds several copies of the same save: the player must pick one.
  for (size_t i = 0; i < list.size(); ++i)
    for (size_t j = i + 1; j < list.size(); ++j)
      if (list[i].name == list[j].name) { error = "several"; return false; }
  RecoverSwap(user_data);
  std::error_code ec;
  const fs::path stage = user_data / L"slots" / L"xbox.tmp";
  fs::remove_all(stage, ec);
  auto fail = [&](const std::string& why) {
    error = why;
    fs::remove_all(stage, ec);
    return false;
  };
  for (size_t n = 0; n < list.size(); ++n) {
    stfs::Package pkg;
    if (!pkg.Open(list[n].file)) return fail("read");
    const fs::path dir = stage / std::to_wstring(n);
    fs::create_directories(dir, ec);
    if (ec) return fail(ec.message());
    size_t files = 0;
    for (size_t i = 0; i < pkg.entries.size(); ++i) {
      const std::string rel = pkg.PathOf(i);
      if (rel.empty() || rel.find("..") != std::string::npos || rel.find(':') != std::string::npos) return fail("format");
      const fs::path dst = dir / Utf8Path(rel);
      if (pkg.entries[i].directory) { fs::create_directories(dst, ec); continue; }
      fs::create_directories(dst.parent_path(), ec);
      if (!pkg.Extract(pkg.entries[i], dst)) return fail("read");
      ++files;
    }
    if (!files) return fail("nosave");
  }
  std::string why;
  if (HasSaves(user_data) && !CreateBackup(user_data, why, true)) return fail(why);
  const fs::path title = CurrentProfile(user_data) / L"545408B6";
  for (size_t n = 0; n < list.size(); ++n) {
    const fs::path name = Utf8Path(list[n].name);
    const fs::path dir = title / L"00000001" / name;
    fs::create_directories(dir.parent_path(), ec);
    if (!SwapFolder(stage / std::to_wstring(n), dir, why)) return fail(why);
    if (!WriteFile(title / L"Headers" / L"00000001" / fs::path(name.wstring() + L".header"), ContentHeader(list[n].name)))
      return fail("write");
  }
  fs::remove_all(stage, ec);
  return true;
}

}  // namespace saves
