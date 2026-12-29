// PICTURES page: the game's screens by what they are for (main menu superstar, show logos, arena pictures, loading and
// match screens, anything else), to save as PNG or replace. WWE '12 PC's Look, Menu backgrounds and Universe logos
// pages. Included by modmaker.cpp after its Ui helpers.
#pragma once

#include "media.h"

namespace {

struct PictureSet {
  const char *fr, *en;
  const char* pac;    // the HD archive
  const char* entry;  // only that entry, or "" = every one
  const char* starts;  // only textures starting so
};

inline constexpr PictureSet kPictureSets[] = {
    {"Catcheur du menu principal", "Main menu superstar", "pac/menu/MnLayHD.pac", "EM00", "the_rock"},
    {"Écran-titre", "Title screen", "pac/menu/MnLayHD.pac", "TITL", ""},
    {"Logos des shows", "Show logos", "pac/menu/MnLayHD.pac", "UMTX", "brandlogo"},
    {"Choix de l'arène", "Arena selection", "pac/menu/MatchHD.pac", "MCAS", ""},
    {"Écrans de chargement", "Loading screens", "pac/menu/LoadHD.pac", "", ""},
    {"Écrans de match", "Match screens", "pac/menu/MatchHD.pac", "", ""},
    {"Cages, échelles et chaises", "Cages, ladders and chairs", "pac/bg/bgEtc.pac", "", ""},
    {"Menus", "Menus", "pac/menu/MnLayHD.pac", "", ""},
};

// The entries of bgEtc.pac that are cages, ladders, chairs and weapons, by their codes.
inline std::string EntryName(const std::string& code) {
  static const std::pair<const char*, std::pair<const char*, const char*>> kNames[] = {
      {"CAGE", {"Cage", "Cage"}},           {"CABU", {"Cage (CABU)", "Cage (CABU)"}},
      {"CABA", {"Cage (CABA)", "Cage (CABA)"}}, {"CELL", {"Hell in a Cell", "Hell in a Cell"}},
      {"LADM", {"Échelles (LADM)", "Ladders (LADM)"}}, {"LADW", {"Échelles (LADW)", "Ladders (LADW)"}},
      {"CHAI", {"Chaises", "Chairs"}},      {"INFE", {"Inferno", "Inferno"}},
      {"WPON", {"Armes", "Weapons"}},       {"WPBS", {"Armes (WPBS)", "Weapons (WPBS)"}}};
  for (const auto& [c, name] : kNames)
    if (code == c) return T(name.first, name.second);
  return code;
}

class PicturesPage {
 public:
  PicturesPage(HWND hwnd, const Folders& folders, std::vector<mm::Change>& changes, std::string& status,
               svrfmt::Image& copied)
      : hwnd_(hwnd), folders_(folders), changes_(changes), status_(status), copied_(copied) {}

  void Choose(int set) { set_ = std::clamp(set, 0, int(std::size(kPictureSets)) - 1); }  // ("--set N")

  void Forget() {
    pac_ = media::Pac();
    entries_.clear();
    shown_.clear();
    loaded_ = -1;
    entry_ = -1;
  }

  void Draw() {
    if (folders_.game.empty()) {
      ImGui::TextWrapped("%s", T("Jeu introuvable.", "Game not found."));
      return;
    }
    ImGui::SetNextItemWidth(300);
    if (ImGui::BeginCombo("##set", T(kPictureSets[set_].fr, kPictureSets[set_].en))) {
      for (int i = 0; i < int(std::size(kPictureSets)); ++i)
        if (ImGui::Selectable(T(kPictureSets[i].fr, kPictureSets[i].en), i == set_)) set_ = i;
      ImGui::EndCombo();
    }
    if (loaded_ != set_) Load();
    if (entries_.size() > 1) {
      ImGui::BeginChild("entries", ImVec2(180, 0), ImGuiChildFlags_Borders);
      for (size_t i = 0; i < entries_.size(); ++i) {
        ImGui::PushID(int(i));
        if (ImGui::Selectable(EntryName(entries_[i].second).c_str(), int(i) == entry_)) Pick(int(i));
        ImGui::PopID();
      }
      ImGui::EndChild();
      ImGui::SameLine();
    }
    ImGui::BeginChild("pictures", ImVec2(0, 0), ImGuiChildFlags_Borders);
    Grid();
    ImGui::EndChild();
  }

 private:
  struct Shown {
    std::string name;
    Bytes dds;
    ComPtr<ID3D11ShaderResourceView> view;
    int w = 0, h = 0;
  };

  // The entries of the set's archive, one per name (the language copies go together).
  void Load() {
    const PictureSet& set = kPictureSets[set_];
    Forget();
    loaded_ = set_;
    pac_ = media::Open(folders_.game, folders_.mods, set.pac);
    if (!pac_) return;
    std::set<std::string> seen;
    auto& kids = pac_.archive->root.kids;
    for (size_t i = 0; i < kids.size(); ++i)
      if ((!*set.entry || kids[i].name == set.entry) &&
          !(std::string_view(set.pac) == "pac/bg/bgEtc.pac" && std::isdigit(uint8_t(kids[i].name[0]))) &&
          seen.insert(kids[i].name).second)
        entries_.push_back({i, kids[i].name});
    if (entries_.size() == 1) Pick(0);
  }

  void Pick(int i) {
    entry_ = i;
    shown_.clear();
    for (const auto& [node, list] : media::Lists(pac_, entries_[size_t(i)].first))
      for (size_t k = 0; k < list.size(); ++k) {
        if (list[k].name.rfind(kPictureSets[set_].starts, 0) != 0) continue;
        Shown s;
        s.name = list[k].name;
        s.dds = list[k].data;
        for (const auto& c : changes_)
          if (c.pac == pac_.path && c.node == node && c.picture == int(k)) s.dds = c.data;
        svrfmt::Image img;
        if (!svrfmt::DdsDecode(s.dds, img) || img.w < 32 || img.h < 16) continue;
        s.view = Upload(img);
        s.w = img.w;
        s.h = img.h;
        shown_.push_back(std::move(s));
      }
  }

  void Grid() {
    if (entry_ < 0) {
      ImGui::TextDisabled("%s", T("Choisissez un écran à gauche.", "Choose a screen on the left."));
      return;
    }
    std::string replace;
    svrfmt::Image with;
    for (size_t i = 0; i < shown_.size(); ++i) {
      const Shown& s = shown_[i];
      ImGui::PushID(int(i));
      ImGui::Text("%s  (%d x %d)", s.name.c_str(), s.w, s.h);
      if (s.view) {
        const float scale = std::min(1.0f, std::min(384.0f / float(s.w), 256.0f / float(s.h)));
        ImGui::Image((ImTextureID)reinterpret_cast<intptr_t>(s.view.Get()), ImVec2(s.w * scale, s.h * scale));
      }
      if (ImGui::Button(T("Remplacer...", "Replace..."))) {
        const fs::path from = PickFile(hwnd_, L"PNG, JPG, BMP, DDS\0*.png;*.jpg;*.jpeg;*.bmp;*.dds\0", L"", false);
        if (!from.empty()) {
          if (mm::LoadImageFile(from, with)) replace = s.name;
          else status_ = T("Image illisible.", "Could not read the picture.");
        }
      }
      if (!copied_.rgba.empty()) {
        ImGui::SameLine();
        if (ImGui::Button(T("Coller l'image copiée", "Paste the copied picture"))) {
          with = copied_;
          replace = s.name;
        }
      }
      ImGui::SameLine();
      if (ImGui::Button(T("Enregistrer en PNG...", "Save as PNG..."))) Save(s);
      ImGui::SameLine();
      if (ImGui::Button(T("Copier l'image", "Copy the picture"))) {
        if (svrfmt::DdsDecode(s.dds, copied_)) status_ = T("Image copiée.", "Picture copied.");
      }
      ImGui::Separator();
      ImGui::PopID();
    }
    if (!replace.empty()) Replace(replace, with);  // (after the list: it is read again)
  }

  void Save(const Shown& s) {
    const fs::path to = PickFile(hwnd_, L"PNG\0*.png\0", SafeName(s.name) + L".png", true, L"png");
    svrfmt::Image img;
    if (to.empty() || !svrfmt::DdsDecode(s.dds, img)) return;
    status_ = mm::SavePng(to, img) ? T("Enregistrée.", "Saved.") : T("Échec de l'enregistrement.", "Could not save it.");
  }

  void Replace(const std::string& texture, const svrfmt::Image& picture) {
    const media::Result r = media::SetNamed(folders_.game, folders_.mods, pac_.path,
                                            entries_[size_t(entry_)].second, texture, picture, changes_);
    if (!r.done) {
      status_ = r.error;
    } else {
      status_ = std::string(T("Image prête (pas encore dans le jeu), copies changées : ",
                              "Picture ready (not in the game yet), copies changed: ")) + std::to_string(r.done);
      if (r.simplified)
        status_ += T(". Un peu simplifiée pour tenir dans la place du jeu.",
                     ". Simplified a little to fit in the game's space.");
    }
    Pick(entry_);
  }

  HWND hwnd_;
  const Folders& folders_;
  std::vector<mm::Change>& changes_;
  std::string& status_;
  svrfmt::Image& copied_;
  media::Pac pac_;
  std::vector<std::pair<size_t, std::string>> entries_;  // (top index, name)
  std::vector<Shown> shown_;
  int set_ = 0, loaded_ = -1, entry_ = -1;
};

}  // namespace
