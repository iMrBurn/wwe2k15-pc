// PS2 SUPERSTARS page: a PS2 SmackDown disc's superstars by name, each attire's pictures to copy (to paste on the
// Superstar and Game pictures pages) or save as PNG. Read only. Included by modmaker.cpp after its Ui helpers.
#pragma once

#include <future>

#include "ps2_disc.h"

namespace {

class Ps2Page {
 public:
  Ps2Page(HWND hwnd, std::string& status, svrfmt::Image& copied) : hwnd_(hwnd), status_(status), copied_(copied) {}
  ~Ps2Page() { Wait(); }

  // A PS2 disc or folder; false when it isn't one of the listed games. Its roster is read in the background.
  bool Open(const fs::path& p) {
    Wait();
    shown_.clear();
    roster_.clear();
    picked_ = -1;
    ready_ = false;
    error_.clear();
    if (!source_.Open(p)) return false;
    const ps2_star::Ps2Game* game = ps2_star::GameOf(source_.Ps2Serial());
    if (!game) return false;
    name_ = game->name;
    loading_ = std::async(std::launch::async, [this, title = game->title] {
      if (!game_.Open(source_, &error_)) return;
      game_.SetOldMaterials(title <= 0x50320003);
      roster_ = ps2_star::Roster(game_, title, ps2_star::Names(source_, title));
    });
    return true;
  }

  void Draw() {
    if (name_.empty()) {
      ImGui::TextWrapped("%s", T("Ouvrez un jeu PS2 depuis « Mes disques de jeux ».",
                                 "Open a PS2 game from \"My game discs\"."));
      return;
    }
    ImGui::Text("%s", name_.c_str());
    if (!ready_) {
      if (loading_.valid() && loading_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
        ImGui::TextUnformatted(T("Lecture du disque...", "Reading the disc..."));
        return;
      }
      Wait();
      ready_ = true;
    }
    if (roster_.empty()) {
      ImGui::TextWrapped("%s", error_.empty() ? T("Aucun catcheur trouvé sur ce disque.", "No superstar found on this disc.")
                                              : error_.c_str());
      return;
    }
    ImGui::BeginChild("ps2names", ImVec2(220, 0), ImGuiChildFlags_Borders);
    for (int i = 0; i < int(roster_.size()); ++i) {
      ImGui::PushID(i);
      if (ImGui::Selectable(roster_[size_t(i)].name.c_str(), i == picked_)) Pick(i, 0);
      ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("ps2pictures", ImVec2(0, 0), ImGuiChildFlags_Borders);
    if (picked_ >= 0) {
      const auto& star = roster_[size_t(picked_)];
      for (int a = 0; a < int(star.models.size()); ++a) {
        if (a) ImGui::SameLine();
        ImGui::PushID(a);
        if (ImGui::RadioButton((std::string(T("Tenue ", "Attire ")) + std::to_string(a + 1)).c_str(), a == attire_))
          Pick(picked_, a);
        ImGui::PopID();
      }
      for (int i = 0; i < int(shown_.size()); ++i) Show(i);
    }
    ImGui::EndChild();
  }

 private:
  struct Shown {
    std::string name;
    svrfmt::Image image;
    ComPtr<ID3D11ShaderResourceView> view;
  };

  void Wait() {
    if (loading_.valid()) loading_.get();
  }

  void Pick(int star, int attire) {
    picked_ = star;
    attire_ = attire;
    shown_.clear();
    ps2_star::Yobj body;
    std::vector<ps2_star::Yobj> parts;
    std::map<std::string, svrfmt::Image> textures;
    std::string why;
    const auto& models = roster_[size_t(star)].models;
    if (size_t(attire) >= models.size() || !game_.Model(models[size_t(attire)], body, parts, textures, &why)) {
      status_ = why;
      return;
    }
    for (auto& [name, image] : textures) {
      Shown s{name, std::move(image), {}};
      s.view = Upload(s.image);
      shown_.push_back(std::move(s));
    }
  }

  void Show(int i) {
    const Shown& s = shown_[size_t(i)];
    ImGui::PushID(100 + i);
    ImGui::Text("%s  (%d x %d)", s.name.c_str(), s.image.w, s.image.h);
    if (s.view) ImGui::Image((ImTextureID)reinterpret_cast<intptr_t>(s.view.Get()), ImVec2(float(s.image.w), float(s.image.h)));
    if (ImGui::Button(T("Copier l'image", "Copy the picture"))) {
      copied_ = s.image;
      status_ = T("Image copiée.", "Picture copied.");
    }
    ImGui::SameLine();
    if (ImGui::Button(T("Enregistrer en PNG...", "Save as PNG..."))) {
      const fs::path to = PickFile(hwnd_, L"PNG\0*.png\0", SafeName(s.name) + L".png", true, L"png");
      if (!to.empty())
        status_ = mm::SavePng(to, s.image) ? T("Enregistrée.", "Saved.") : T("Échec de l'enregistrement.", "Could not save it.");
    }
    ImGui::PopID();
  }

  HWND hwnd_;
  std::string& status_;
  svrfmt::Image& copied_;
  mm::Source source_;
  ps2_star::Game game_;
  std::vector<ps2_star::Superstar> roster_;
  std::vector<Shown> shown_;
  std::string name_, error_;
  std::future<void> loading_;
  int picked_ = -1, attire_ = 0;
  bool ready_ = false;
};

}  // namespace
