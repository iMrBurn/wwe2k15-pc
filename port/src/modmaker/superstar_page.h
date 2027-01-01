// SUPERSTAR page: a superstar's portraits, grid icon, crowd signs and entrance video (media.h). WWE '12 PC's Media,
// Crowd signs and Videos pages (after Kaiko's), in one page per superstar. Included by modmaker.cpp after its Ui
// helpers.
#pragma once

#include "media.h"

namespace {

class SuperstarPage {
 public:
  SuperstarPage(HWND hwnd, const Folders& folders, std::vector<mm::Change>& changes, std::vector<mm::WholeFile>& files,
                std::string& status, const svrfmt::Image& copied)
      : hwnd_(hwnd), folders_(folders), changes_(changes), files_(files), status_(status), copied_(copied) {}

  // The game's files or the pending changes moved: look again.
  void Forget() {
    pacs_.clear();
    pictures_.clear();
    signs_of_ = videos_of_ = 0;
  }

  void Draw() {
    if (folders_.game.empty()) {
      ImGui::TextWrapped("%s", T("Jeu introuvable.", "Game not found."));
      return;
    }
    if (!loaded_) {
      roster_ = media::Roster(folders_.game);
      loaded_ = true;
    }
    ImGui::BeginChild("roster", ImVec2(260, 0), ImGuiChildFlags_Borders);
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##find", T("Chercher un catcheur", "Find a superstar"), filter_, sizeof(filter_));
    std::string want = filter_;
    for (char& c : want) c = char(std::toupper(static_cast<unsigned char>(c)));
    for (const auto& s : roster_) {
      if (s.name.find(want) == std::string::npos) continue;
      ImGui::PushID(s.number);
      if (ImGui::Selectable(s.name.c_str(), s.number == number_)) {
        number_ = s.number;
        name_ = s.name;
        pictures_.clear();
      }
      ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("star", ImVec2(0, 0), ImGuiChildFlags_Borders);
    if (!number_) {
      ImGui::TextDisabled("%s", T("Choisissez un catcheur à gauche.", "Choose a superstar on the left."));
    } else if (ImGui::BeginTabBar("tabs")) {
      ImGui::SameLine();
      if (ImGui::BeginTabItem(T("Portraits", "Portraits"))) {
        Portraits();
        ImGui::EndTabItem();
      }
      if (ImGui::BeginTabItem(T("Pancartes", "Crowd signs"))) {
        Signs();
        ImGui::EndTabItem();
      }
      if (ImGui::BeginTabItem(T("Vidéo d'entrée", "Entrance video"))) {
        Video();
        ImGui::EndTabItem();
      }
      ImGui::EndTabBar();
    }
    ImGui::EndChild();
  }

 private:
  struct Shown {
    ComPtr<ID3D11ShaderResourceView> view;
    int w = 0, h = 0;
  };

  media::Pac& Arc(const std::string& pac) {
    auto at = pacs_.find(pac);
    if (at == pacs_.end()) at = pacs_.emplace(pac, media::Open(folders_.game, folders_.mods, pac)).first;
    return at->second;
  }

  const mm::Change* Pending(const std::string& pac, const std::string& node) const {
    for (const auto& c : changes_)
      if (c.pac == pac && c.node == node) return &c;
    return nullptr;
  }

  // The picture at a node as it will be (a pending change first), drawn at most `size` wide.
  void Show(const std::string& pac, const std::string& node, float size, bool sign = false) {
    const std::string key = pac + "|" + node;
    auto at = pictures_.find(key);
    if (at == pictures_.end()) {
      const mm::Change* c = Pending(pac, node);
      const Bytes data = c ? c->data : sign ? media::SignPicture(Arc(pac), node) : media::NodeData(Arc(pac), node);
      svrfmt::Image img;
      Shown s;
      if (media::TgaDecode(data, img) || svrfmt::DdsDecode(data, img)) {
        s.view = Upload(img);
        s.w = img.w;
        s.h = img.h;
      }
      at = pictures_.emplace(key, std::move(s)).first;
    }
    const Shown& s = at->second;
    if (!s.view) {
      ImGui::TextDisabled("%s", T("(aperçu impossible)", "(no preview)"));
      return;
    }
    const float scale = std::min(size / float(s.w), size / float(s.h));
    ImGui::Image((ImTextureID)reinterpret_cast<intptr_t>(s.view.Get()), ImVec2(s.w * scale, s.h * scale));
  }

  // The two ways to give a picture: a file, or the one copied from the game files page (this game's or another's).
  bool Choose(const char* label, svrfmt::Image& img) {
    ImGui::PushID(label);
    bool chosen = ImGui::Button(label) && PickPicture(img);
    if (!copied_.rgba.empty() && ImGui::Button(T("Coller l'image copiée", "Paste the copied picture"))) {
      img = copied_;
      chosen = true;
    }
    ImGui::PopID();
    return chosen;
  }

  bool PickPicture(svrfmt::Image& img) {
    const fs::path from = PickFile(hwnd_, L"PNG, JPG, BMP, DDS\0*.png;*.jpg;*.jpeg;*.bmp;*.dds\0", L"", false);
    if (from.empty()) return false;
    if (mm::LoadImageFile(from, img)) return true;
    status_ = T("Image illisible.", "Could not read the picture.");
    return false;
  }

  void Say(const media::Result& r) {
    pictures_.clear();
    if (!r.done) {
      status_ = r.error;
      return;
    }
    status_ = T("Image prête (pas encore dans le jeu).", "Picture ready (not in the game yet).");
    if (r.simplified)
      status_ += T(" Elle a été un peu simplifiée pour tenir dans la place du jeu.",
                   " It was simplified a little to fit in the game's space.");
  }

  void Portraits() {
    ImGui::TextWrapped("%s", T("De préférence un PNG à fond transparent. L'image est ajustée à la bonne taille.",
                               "Best a PNG with a transparent background. The picture is fitted to the right size."));
    const char* names[3] = {T("Portrait 1 (buste)", "Portrait 1 (bust)"), T("Portrait 2 (mi-corps)", "Portrait 2 (half)"),
                            T("Portrait 3 (petit)", "Portrait 3 (small)")};
    for (int i = 0; i < 3; ++i) {
      media::Pac& p = Arc(media::kPortraitPacs[0]);
      const std::string node = media::TopEntry(p, media::kPortraits[i], media::Number(number_));
      ImGui::PushID(i);
      ImGui::BeginGroup();
      ImGui::TextUnformatted(names[i]);
      if (node.empty()) {
        ImGui::TextDisabled("%s", T("(aucun)", "(none)"));
      } else {
        Show(media::kPortraitPacs[0], node, 220);
        svrfmt::Image img;
        if (Choose(T("Choisir une image...", "Choose a picture..."), img))
          Say(media::SetPortrait(folders_.game, folders_.mods, number_, i, img, changes_));
      }
      ImGui::EndGroup();
      ImGui::PopID();
      // Side by side only while the next one fits: a narrow window cut the third off.
      if (i < 2 && ImGui::GetItemRectMax().x + 240.0f < ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x)
        ImGui::SameLine();
    }
    ImGui::Separator();
    ImGui::TextUnformatted(T("Icône de la grille de sélection", "Selection grid icon"));
    media::Pac& p = Arc("pac/menu/menuHD.pac");
    const auto list = media::IdList(p, "MENU", "SSFD");
    const auto at = list.find(uint32_t(number_));
    if (at == list.end()) {
      ImGui::TextDisabled("%s", T("(aucune)", "(none)"));
      return;
    }
    Show("pac/menu/menuHD.pac", at->second, 96);
    svrfmt::Image img;
    if (Choose(T("Choisir une image...##icon", "Choose a picture...##icon"), img))
      Say(media::SetIcon(folders_.game, folders_.mods, number_, img, changes_));
  }

  void Signs() {
    media::Pac& p = Arc("pac/audience.pac");
    if (signs_of_ != number_) {
      signs_ = media::Signs(p, number_);
      signs_of_ = number_;
    }
    if (signs_.empty()) {
      ImGui::TextDisabled("%s", T("Aucune pancarte pour ce catcheur.", "No signs for this superstar."));
      return;
    }
    ImGui::TextWrapped("%s", T("Les pancartes sont toutes petites (64 x 64) : un grand texte simple rend le mieux.",
                               "Signs are tiny (64 x 64): large, simple lettering works best."));
    int i = 0;
    for (const auto& [id, node] : signs_) {
      ImGui::PushID(int(id));
      ImGui::BeginGroup();
      Show("pac/audience.pac", node, 128, true);
      svrfmt::Image img;
      if (Choose(T("Remplacer...", "Replace..."), img))
        Say(media::SetSign(folders_.game, folders_.mods, node, img, changes_));
      ImGui::EndGroup();
      ImGui::PopID();
      if (++i % 5) ImGui::SameLine();
    }
  }

  void Video() {
    if (videos_of_ != number_) {
      videos_ = media::Videos(folders_.game, number_);
      videos_of_ = number_;
    }
    ImGui::TextWrapped("%s", T("Le jeu lit des vidéos Bink 2 (.bk2) en 320 x 320 : le haut pour le titantron, le bas "
                               "pour le petit écran. Fabriquez le .bk2 avec les outils gratuits RAD Video Tools.",
                               "The game plays Bink 2 videos (.bk2), 320 x 320: the top for the titantron, the bottom "
                               "for the small screen. Make the .bk2 with the free RAD Video Tools."));
    if (videos_.empty()) ImGui::TextDisabled("%s", T("Aucune vidéo pour ce catcheur.", "No video for this superstar."));
    for (const auto& path : videos_) {
      ImGui::PushID(path.c_str());
      const bool pending = std::any_of(files_.begin(), files_.end(), [&](const mm::WholeFile& f) { return f.path == path; });
      ImGui::Text("%s%s", path.substr(path.rfind('/') + 1).c_str(), pending ? T("  (remplacée)", "  (replaced)") : "");
      ImGui::SameLine(320);
      if (ImGui::Button(T("Remplacer par un .bk2...", "Replace with a .bk2..."))) Replace(path);
      ImGui::PopID();
    }
  }

  void Replace(const std::string& path) {
    const fs::path from = PickFile(hwnd_, L"Bink 2 (*.bk2)\0*.bk2\0", L"", false);
    if (from.empty()) return;
    mm::WholeFile f{path, {}};
    media::VideoInfo v;
    if (!mm::ReadAll(from, f.data) || !media::ReadVideo(f.data, v)) {
      status_ = T("Ce n'est pas une vidéo Bink 2 (.bk2).", "This is not a Bink 2 (.bk2) video.");
      return;
    }
    if (f.data.size() > (100u << 20)) {
      status_ = T("Vidéo trop grosse (100 Mo au plus).", "Video too large (100 MB at most).");
      return;
    }
    files_.erase(std::remove_if(files_.begin(), files_.end(), [&](const mm::WholeFile& x) { return x.path == path; }),
                 files_.end());
    files_.push_back(std::move(f));
    status_ = T("Vidéo prête (pas encore dans le jeu).", "Video ready (not in the game yet).");
    if (v.width != 320 || v.height != 320)
      status_ += std::string(T(" Attention : ", " Warning: ")) + std::to_string(v.width) + " x " +
                 std::to_string(v.height) + T(" au lieu de 320 x 320.", " instead of 320 x 320.");
  }

  HWND hwnd_;
  const Folders& folders_;
  std::vector<mm::Change>& changes_;
  std::vector<mm::WholeFile>& files_;
  std::string& status_;
  const svrfmt::Image& copied_;
  bool loaded_ = false;
  std::vector<media::Star> roster_;
  std::map<std::string, media::Pac> pacs_;
  std::map<std::string, Shown> pictures_;
  std::map<uint32_t, std::string> signs_;
  std::vector<std::string> videos_;
  int number_ = 0, signs_of_ = 0, videos_of_ = 0;
  std::string name_;
  char filter_[48] = {};
};

}  // namespace
