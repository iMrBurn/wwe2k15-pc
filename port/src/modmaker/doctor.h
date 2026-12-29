// CHECK MODS (no UI): what will go wrong in the game with the installed mods, in plain words. The idea is Kaiko's
// mod_check.cpp, as in WWE '12 PC's mod_doctor.h. Nothing is written.
#pragma once

#include "../launcher/mods.h"
#include "media.h"

namespace doctor {

namespace fs = std::filesystem;

struct Finding {
  enum Kind {
    kBroken,      // the mod file can't be read
    kMissing,     // it changes a file this game folder doesn't have
    kDoesNotFit,  // its change can't be made in the player's files
    kOverlap,     // two mods change the same thing
    kOwnFile,     // a file put in mods by hand hides the mods' one
    kVideoSize,   // not 320 x 320
    kNotBuilt     // on, but not in the game yet (install or switch it again)
  } kind;
  std::string mod, what, detail;
};

inline std::vector<Finding> Check(const fs::path& game, const fs::path& mods) {
  std::vector<Finding> out;
  const auto deployed = svrmods::ReadDeployed(mods);
  std::map<std::string, std::string> taken;  // what -> the mod that has it
  std::map<std::string, svrfmt::Bytes> originals;
  std::set<std::string> targets;  // archives and files the mods that are on want
  std::error_code ec;
  for (const svrmods::Info& info : svrmods::List(mods)) {
    mm::Mod m;
    std::string why;
    if (!svrmods::LoadMod(info.dir, m, why)) {
      out.push_back({Finding::kBroken, info.name, {}, why});
      continue;
    }
    if (!info.on) continue;
    std::map<std::string, std::vector<mm::Change>> by_pac;
    for (const auto& c : m.changes) {
      targets.insert(svrmods::Lower(c.pac));  // (as the launcher records them: without case)
      const std::string key = svrmods::Lower(c.pac) + "|" + c.node + "|" + std::to_string(c.picture);
      const auto [at, fresh] = taken.emplace(key, info.name);
      if (!fresh) out.push_back({Finding::kOverlap, info.name, c.pac + ": " + c.label, at->second});
      else by_pac[c.pac].push_back(c);
    }
    for (const auto& [pac, list] : by_pac) {
      auto original = originals.find(pac);
      if (original == originals.end()) {
        original = originals.emplace(pac, svrfmt::Bytes()).first;
        mm::ReadAll(game / mm::FromU8(pac), original->second);
      }
      if (original->second.empty()) {
        out.push_back({Finding::kMissing, info.name, pac, {}});
        continue;
      }
      svrfmt::Bytes built;
      if (const std::string e = mm::Build(original->second, list, built); !e.empty())
        out.push_back({Finding::kDoesNotFit, info.name, pac, e});
    }
    for (const auto& f : m.files) {
      targets.insert(svrmods::Lower(f.path));
      const auto [at, fresh] = taken.emplace(svrmods::Lower(f.path), info.name);
      if (!fresh) out.push_back({Finding::kOverlap, info.name, f.path, at->second});
      media::VideoInfo v;
      if (media::ReadVideo(f.data, v) && (v.width != 320 || v.height != 320))
        out.push_back({Finding::kVideoSize, info.name, f.path,
                       std::to_string(v.width) + " x " + std::to_string(v.height)});
    }
  }
  for (const std::string& target : targets) {
    const fs::path file = mods / mm::FromU8(target);
    const auto ours = deployed.find(target);
    svrmods::Stamp stamp;
    if (!svrmods::StampOf(file, stamp)) out.push_back({Finding::kNotBuilt, {}, target, {}});
    else if (ours == deployed.end() || !(stamp == ours->second)) out.push_back({Finding::kOwnFile, {}, target, {}});
  }
  return out;
}

}  // namespace doctor
