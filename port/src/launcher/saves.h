// Save-data backups for the launcher.
//
// Game saves live in the user data folder under one folder per profile XUID (16 hex digits,
// for example B13EBABEBABEBABE\545408B6\00000001). 0000000000000000 holds installed DLC and
// xbox_cache the HDD cache: neither is save data. A backup copies every profile folder into
// <user data>\backups\<yyyy-mm-dd_hh-mm-ss>\.
#pragma once

#include <algorithm>
#include <chrono>
#include <ctime>
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace saves {
namespace fs = std::filesystem;

inline bool IsProfileFolder(const fs::path& p) {
  const std::wstring n = p.filename().wstring();
  if (n.size() != 16 || n == L"0000000000000000") return false;
  return std::all_of(n.begin(), n.end(), [](wchar_t c) { return iswxdigit(c) != 0; });
}

inline std::vector<fs::path> ProfileFolders(const fs::path& user_data) {
  std::vector<fs::path> out;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(user_data, ec))
    if (e.is_directory(ec) && IsProfileFolder(e.path())) out.push_back(e.path());
  return out;
}

inline uint64_t FolderSize(const fs::path& p, int* files = nullptr) {
  uint64_t total = 0;
  std::error_code ec;
  for (const auto& e : fs::recursive_directory_iterator(p, ec)) {
    if (e.is_regular_file(ec)) {
      total += e.file_size(ec);
      if (files) ++*files;
    }
  }
  return total;
}

inline bool HasSaves(const fs::path& user_data) {
  for (const auto& p : ProfileFolders(user_data))
    if (FolderSize(p) > 0) return true;
  return false;
}

struct Backup {
  fs::path path;
  std::string name;  // yyyy-mm-dd_hh-mm-ss, plus "_2"... within one second, plus "_safe" for safety copies
  uint64_t bytes = 0;
};

inline fs::path BackupRoot(const fs::path& user_data) { return user_data / L"backups"; }

// A copy made automatically before something replaces the save (slot load, import, restore).
inline bool IsSafetyBackup(const std::string& name) { return name.find("_safe") != std::string::npos; }

inline std::vector<Backup> ListBackups(const fs::path& user_data) {
  std::vector<Backup> out;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(BackupRoot(user_data), ec)) {
    if (!e.is_directory(ec) || e.path().extension() == L".tmp") continue;  // .tmp = copy that did not finish
    out.push_back({e.path(), e.path().filename().string(), FolderSize(e.path())});
  }
  std::sort(out.begin(), out.end(), [](const Backup& a, const Backup& b) { return a.name > b.name; });
  return out;
}

inline std::string Timestamp() {
  const std::time_t t = std::time(nullptr);
  std::tm tm{};
  localtime_s(&tm, &t);
  char buf[32];
  std::strftime(buf, sizeof(buf), "%Y-%m-%d_%H-%M-%S", &tm);
  return buf;
}

// Copies every profile folder of `from` into `to` (created).
inline bool CopyProfiles(const fs::path& from, const fs::path& to, std::string& error) {
  std::error_code ec;
  fs::create_directories(to, ec);
  for (const auto& p : ProfileFolders(from)) {
    fs::copy(p, to / p.filename(), fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    if (ec) { error = ec.message(); return false; }
  }
  return true;
}

// Copies every profile folder into a new backup. Returns false when there is nothing to save or the copy
// failed (nothing half-made is left behind). An existing backup is never written into.
inline bool CreateBackup(const fs::path& user_data, std::string& error, bool safety = false) {
  if (!HasSaves(user_data)) { error = "empty"; return false; }
  const std::string stamp = Timestamp(), suffix = safety ? "_safe" : "";
  std::error_code ec;
  fs::path dst = BackupRoot(user_data) / (stamp + suffix);
  for (int i = 2; fs::exists(dst, ec); ++i) dst = BackupRoot(user_data) / (stamp + "_" + std::to_string(i) + suffix);
  const fs::path tmp = dst.wstring() + L".tmp";
  fs::remove_all(tmp, ec);
  if (!CopyProfiles(user_data, tmp, error)) { fs::remove_all(tmp, ec); return false; }
  fs::rename(tmp, dst, ec);
  if (ec) { error = ec.message(); fs::remove_all(tmp, ec); return false; }
  return true;
}

// Keeps the newest `keep` backups, and as many safety copies (they never push each other out).
inline void PruneBackups(const fs::path& user_data, size_t keep) {
  std::error_code ec;
  size_t normal = 0, safety = 0;
  for (const auto& b : ListBackups(user_data))
    if ((IsSafetyBackup(b.name) ? ++safety : ++normal) > keep) fs::remove_all(b.path, ec);
}

// ---- Replacing the current save ----
// The new profile folders are copied aside first, then swapped in by renames, so a full disk or a locked
// file leaves the current save where it was.

inline fs::path SwapNew(const fs::path& user_data) { return user_data / L"slots" / L"swap.new"; }
inline fs::path SwapOld(const fs::path& user_data) { return user_data / L"slots" / L"swap.old"; }

// Puts the save back if the launcher was closed in the middle of a swap.
inline void RecoverSwap(const fs::path& user_data) {
  std::error_code ec;
  for (const auto& p : ProfileFolders(SwapOld(user_data)))
    if (!fs::exists(user_data / p.filename(), ec)) fs::rename(p, user_data / p.filename(), ec);
}

// Replaces the current profile folders with those of `from`, after a safety backup.
inline bool ReplaceCurrent(const fs::path& user_data, const fs::path& from, std::string& error) {
  RecoverSwap(user_data);
  if (!HasSaves(from)) { error = "empty"; return false; }
  std::string why;
  if (HasSaves(user_data) && !CreateBackup(user_data, why, true)) { error = why; return false; }
  std::error_code ec;
  const fs::path fresh = SwapNew(user_data), old = SwapOld(user_data);
  fs::remove_all(fresh, ec);
  fs::remove_all(old, ec);
  if (!CopyProfiles(from, fresh, error)) { fs::remove_all(fresh, ec); return false; }
  fs::create_directories(old, ec);
  std::vector<fs::path> moved, placed;
  bool ok = true;
  for (const auto& p : ProfileFolders(user_data)) {
    fs::rename(p, old / p.filename(), ec);
    if (ec) { ok = false; break; }
    moved.push_back(p);
  }
  if (ok)
    for (const auto& p : ProfileFolders(fresh)) {
      fs::rename(p, user_data / p.filename(), ec);
      if (ec) { ok = false; break; }
      placed.push_back(user_data / p.filename());
    }
  if (!ok) {
    error = ec.message();
    for (const auto& p : placed) fs::remove_all(p, ec);
    RecoverSwap(user_data);
  } else {
    fs::remove_all(old, ec);
  }
  fs::remove_all(fresh, ec);
  return ok;
}

inline bool RestoreBackup(const fs::path& user_data, const Backup& b, std::string& error) {
  return ReplaceCurrent(user_data, b.path, error);
}

}  // namespace saves
