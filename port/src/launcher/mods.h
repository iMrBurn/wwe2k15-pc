// .svrmod mods for the MODS page: install, switch on / off, remove (the idea and the on / off / deployed-list
// layout come from WWE '12 PC's launcher mods.h; the .svrmod name from Kaiko's SvR 2011 port).
//
// A 2K15 .svrmod is a "patch" mod (src/modmaker/mod_core.h): only the changed entries of the game's .pac
// archives, never a whole game file. So the launcher keeps the mods apart and rebuilds the changed archives
// from the game's own ones, with every mod that is on:
//   mods\.svrmods\Patch\<id>\mod.svrmod   an installed mod; a "disabled" file beside it switches it off
//   mods\pac\...                          the rebuilt archives the game reads instead of its own
//   mods\movies\...                       a mod's whole files (videos), written the same way
//   mods\.svrmods\deployed.txt            which archives the launcher wrote (path, size, time)
// An archive the player put in mods by hand (or the Mod Maker wrote there) is never replaced or deleted.
// Of two mods changing the same entry, the first one (by folder name) wins.
#pragma once

#include <set>

#include "../modmaker/mod_core.h"
#include "game_process.h"

namespace svrmods {

namespace fs = std::filesystem;

struct Info {
  fs::path dir;
  std::string id, name, author, version;
  size_t changes = 0;
  bool on = true;
  bool broken = false;  // the file can't be read any more
};

// Something that was left out, and why. `text` is the mod or the archive, `detail` mod_core's message.
struct Problem {
  enum Kind { kPlayerFile, kOverlap, kBuild, kMissingGameFile, kWrite, kBrokenMod } kind;
  std::string text, detail;
};

inline fs::path Root(const fs::path& mods) { return mods / L".svrmods"; }
inline fs::path ModsOf(const fs::path& mods) { return Root(mods) / L"Patch"; }

inline bool LoadMod(const fs::path& dir, mm::Mod& m, std::string& error) {
  svrfmt::Bytes zip;
  if (!mm::ReadAll(dir / L"mod.svrmod", zip)) {
    error = "can't read the file";
    return false;
  }
  error = mm::ReadMod(zip, m);
  return error.empty();
}

// Paths of the mods folder are compared without case (Windows): one spelling per file.
inline std::string Lower(std::string s) {
  for (char& c : s) c = char(tolower(static_cast<unsigned char>(c)));
  return s;
}

inline std::vector<Info> List(const fs::path& mods) {
  // A mod with a video is large: it is only unpacked again when its file changed (path -> size, time, info).
  static std::map<std::wstring, std::pair<std::pair<uintmax_t, long long>, Info>> cache;
  std::vector<Info> out;
  std::error_code ec;
  for (fs::directory_iterator it(ModsOf(mods), ec), end; !ec && it != end; it.increment(ec)) {
    if (!it->is_directory(ec)) continue;
    Info info;
    info.dir = it->path();
    info.id = mm::U8(info.dir.filename());
    info.on = !fs::exists(info.dir / L"disabled", ec);
    const fs::path file = info.dir / L"mod.svrmod";
    const std::pair<uintmax_t, long long> stamp{fs::file_size(file, ec),
                                                fs::last_write_time(file, ec).time_since_epoch().count()};
    if (const auto known = cache.find(file.wstring()); !ec && known != cache.end() && known->second.first == stamp) {
      const bool on = info.on;
      info = known->second.second;
      info.on = on;
      out.push_back(std::move(info));
      continue;
    }
    ec.clear();
    mm::Mod m;
    std::string why;
    if (LoadMod(info.dir, m, why)) {
      info.name = m.name.empty() ? info.id : m.name;
      info.author = m.author;
      info.version = m.version;
      info.changes = m.changes.size() + m.files.size();
    } else {
      info.name = info.id;
      info.broken = true;
    }
    cache[file.wstring()] = {stamp, info};
    out.push_back(std::move(info));
  }
  std::sort(out.begin(), out.end(), [](const Info& a, const Info& b) { return a.id < b.id; });
  return out;
}

inline std::string FolderName(const std::string& id) {
  std::string s;
  for (const unsigned char c : id)
    s += (isalnum(c) || c == '_' || c == '-' || c == '.') && c < 0x80 ? char(c) : '_';
  if (s.size() > 64) s.resize(64);
  if (s.find_first_not_of('.') == std::string::npos) s = "mod";
  return s;
}

// Copies the .svrmod into mods\.svrmods (a mod with the same id is replaced and stays on / off as it was).
// Returns "" and the mod's name, or why it was refused.
inline std::string Add(const fs::path& mods, const fs::path& file, std::string& name) {
  svrfmt::Bytes zip;
  if (!mm::ReadAll(file, zip)) return "can't read the file";
  mm::Mod m;
  if (const std::string why = mm::ReadMod(zip, m); !why.empty()) return why;
  const std::string id = FolderName(m.id.empty() ? mm::U8(file.stem()) : m.id);
  if (!mm::WriteAll(ModsOf(mods) / mm::FromU8(id) / L"mod.svrmod", zip)) return "can't write into the mods folder";
  name = m.name.empty() ? id : m.name;
  return {};
}

inline void SetOn(const Info& m, bool on) {
  std::error_code ec;
  if (on) fs::remove(m.dir / L"disabled", ec);
  else std::ofstream(m.dir / L"disabled").put('\n');
}

inline bool Remove(const Info& m) {
  std::error_code ec;
  fs::remove_all(m.dir, ec);
  return !ec;
}

// ---- rebuilding mods\pac ----

struct Stamp {
  uintmax_t size = 0;
  long long time = 0;
  bool operator==(const Stamp& o) const { return size == o.size && time == o.time; }
};

inline bool StampOf(const fs::path& p, Stamp& s) {
  std::error_code ec;
  s.size = fs::file_size(p, ec);
  if (ec) return false;
  s.time = fs::last_write_time(p, ec).time_since_epoch().count();
  return !ec;
}

inline std::map<std::string, Stamp> ReadDeployed(const fs::path& mods) {
  std::map<std::string, Stamp> out;
  std::ifstream in(Root(mods) / L"deployed.txt", std::ios::binary);
  std::string line;
  while (std::getline(in, line)) {
    const size_t a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
    if (b == std::string::npos) continue;
    const std::string pac = Lower(line.substr(0, a));
    if (!mm::SafePac(pac) && !mm::SafeFile(pac)) continue;  // only ever pac/... and movies/... below mods
    out[pac] = {std::strtoull(line.c_str() + a + 1, nullptr, 10), std::strtoll(line.c_str() + b + 1, nullptr, 10)};
  }
  return out;
}

inline void WriteDeployed(const fs::path& mods, const std::map<std::string, Stamp>& list) {
  std::string text;
  for (const auto& [pac, s] : list) text += pac + "\t" + std::to_string(s.size) + "\t" + std::to_string(s.time) + "\n";
  mm::WriteAll(Root(mods) / L"deployed.txt", svrfmt::Bytes(text.begin(), text.end()));
}

// Writes mods\pac from the game's archives and every mod that is on; takes back what is no longer wanted.
inline std::vector<Problem> Deploy(const fs::path& game, const fs::path& mods) {
  std::vector<Problem> problems;
  // pac -> (mod's name, its changes for that archive), in mod order.
  std::map<std::string, std::vector<std::pair<std::string, std::vector<mm::Change>>>> wanted;
  std::map<std::string, std::string> taken;  // "pac|node" -> pictures already changed there (",-1," = all of it)
  std::map<std::string, svrfmt::Bytes> whole;  // path -> the whole file of the first mod that has it
  for (const Info& info : List(mods)) {
    if (!info.on) continue;
    mm::Mod m;
    std::string why;
    if (!LoadMod(info.dir, m, why)) {
      problems.push_back({Problem::kBrokenMod, info.name, why});
      continue;
    }
    for (auto& f : m.files)
      if (!whole.emplace(Lower(f.path), std::move(f.data)).second) problems.push_back({Problem::kOverlap, info.name, f.path});
    std::map<std::string, std::vector<mm::Change>> by_pac;
    std::map<std::string, std::string> mine;
    for (auto& c : m.changes) {
      c.pac = Lower(c.pac);
      const std::string key = c.pac + "|" + c.node, pic = "," + std::to_string(c.picture) + ",";
      const auto t = taken.find(key);
      if (t != taken.end() && (c.picture < 0 || t->second.find(",-1,") != std::string::npos ||
                               t->second.find(pic) != std::string::npos)) {
        problems.push_back({Problem::kOverlap, info.name, c.pac + ": " + c.label});
        continue;
      }
      mine[key] += pic;
      by_pac[c.pac].push_back(std::move(c));
    }
    for (const auto& [key, pics] : mine) taken[key] += pics;
    for (auto& [pac, list] : by_pac) wanted[pac].emplace_back(info.name, std::move(list));
  }

  std::map<std::string, Stamp> deployed = ReadDeployed(mods), now;
  std::error_code ec;
  for (const auto& [pac, list] : wanted) {
    const fs::path target = mods / mm::FromU8(pac);
    const auto ours = deployed.find(pac);
    Stamp stamp;
    if (fs::exists(target, ec) && !(ours != deployed.end() && StampOf(target, stamp) && stamp == ours->second)) {
      problems.push_back({Problem::kPlayerFile, pac, {}});
      continue;
    }
    svrfmt::Bytes original;
    if (!mm::ReadAll(game / mm::FromU8(pac), original)) {
      problems.push_back({Problem::kMissingGameFile, pac, {}});
      continue;
    }
    // All at once; if that fails, one mod at a time so that only the one that does not fit is left out.
    std::vector<mm::Change> all;
    for (const auto& [name, changes] : list) all.insert(all.end(), changes.begin(), changes.end());
    svrfmt::Bytes built;
    if (!mm::Build(original, all, built).empty()) {
      std::vector<mm::Change> good;
      built.clear();
      for (const auto& [name, changes] : list) {
        std::vector<mm::Change> attempt = good;
        attempt.insert(attempt.end(), changes.begin(), changes.end());
        svrfmt::Bytes out;
        if (const std::string why = mm::Build(original, attempt, out); !why.empty()) {
          problems.push_back({Problem::kBuild, name, pac + ": " + why});
        } else {
          good = std::move(attempt);
          built = std::move(out);
        }
      }
      if (good.empty()) continue;
    }
    if (!mm::WriteAll(target, built) || !StampOf(target, stamp)) {
      problems.push_back({Problem::kWrite, pac, {}});
      continue;
    }
    now[pac] = deployed[pac] = stamp;
    WriteDeployed(mods, deployed);
  }
  for (const auto& [path, data] : whole) {
    const fs::path target = mods / mm::FromU8(path);
    const auto ours = deployed.find(path);
    Stamp stamp;
    if (fs::exists(target, ec) && !(ours != deployed.end() && StampOf(target, stamp) && stamp == ours->second)) {
      problems.push_back({Problem::kPlayerFile, path, {}});
      continue;
    }
    if (!mm::WriteAll(target, data) || !StampOf(target, stamp)) {
      problems.push_back({Problem::kWrite, path, {}});
      continue;
    }
    now[path] = deployed[path] = stamp;
    WriteDeployed(mods, deployed);
  }
  // Take back the archives written before and not rebuilt now (only while they are still ours).
  for (const auto& [pac, old] : deployed) {
    if (now.count(pac)) continue;
    const fs::path target = mods / mm::FromU8(pac);
    Stamp stamp;
    if (!StampOf(target, stamp) || !(stamp == old)) continue;
    if (!fs::remove(target, ec) || ec) {
      now[pac] = old;  // still there: keep it on the list
      problems.push_back({Problem::kWrite, pac, {}});
    }
  }
  WriteDeployed(mods, now);
  return problems;
}

}  // namespace svrmods
