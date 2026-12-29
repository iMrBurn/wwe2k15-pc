// MY GAME DISCS page: the player's other wrestling games, added once (a disc image or a game folder, Xbox 360 or
// PS2) and kept in modmaker_discs.txt next to the Mod Maker, one "id|path" line each, as WWE '12 PC's game_discs.h
// (its title ids too). Read only, nothing is copied. Included by modmaker.cpp after its Ui helpers.
#pragma once

#include <shobjidl.h>

#include "ps2_disc.h"

namespace {

struct Wrestling {
  uint32_t title;
  const char* name;
};
inline constexpr Wrestling kWrestling[] = {
    {0x545107E0, "WWE SmackDown vs. Raw 2007"}, {0x5451080B, "WWE SmackDown vs. Raw 2008"},
    {0x54510826, "WWE SmackDown vs. Raw 2009"}, {0x54510844, "WWE SmackDown vs. Raw 2010"},
    {0x5451085D, "WWE SmackDown vs. Raw 2011"}, {0x54510890, "WWE '12"},
    {0x545108B4, "WWE '13"},                    {0x545408B2, "WWE 2K14"},
    {0x545408B6, "WWE 2K15"},                   {0x315A07D2, "WWE 2K16"},
    {0x545408BA, "WWE 2K17"},
};

struct Disc {
  std::string id;  // 360: the title id in hex; PS2: "PS2:SLES_123.45"
  fs::path path;
};

// The disc's id, or "" when it is neither an Xbox 360 nor a PS2 game.
inline std::string DiscId(const mm::Source& s) {
  if (s.console() == mm::Source::Console::kPs2) return "PS2:" + s.Ps2Serial();
  if (const uint32_t title = s.Title()) {
    char t[16];
    std::snprintf(t, sizeof(t), "%08X", title);
    return t;
  }
  return {};
}

inline std::string DiscName(const Disc& d) {
  if (d.id.rfind("PS2:", 0) == 0) {
    const ps2_star::Ps2Game* g = ps2_star::GameOf(d.id.substr(4));
    return (g ? std::string(g->name) : mm::U8(d.path.stem())) + "  (PS2, " + d.id.substr(4) + ")";
  }
  const uint32_t title = uint32_t(std::strtoul(d.id.c_str(), nullptr, 16));
  for (const Wrestling& w : kWrestling)
    if (w.title == title) return std::string(w.name) + "  (Xbox 360)";
  return mm::U8(d.path.stem()) + "  (Xbox 360, " + d.id + ")";
}

class DiscsPage {
 public:
  DiscsPage(HWND hwnd, std::string& status) : hwnd_(hwnd), status_(status) {}

  void Load(const fs::path& file) {
    file_ = file;
    std::ifstream f(file);
    std::string line;
    while (std::getline(f, line)) {
      while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
      const size_t bar = line.find('|');
      if (bar != std::string::npos) list_.push_back({line.substr(0, bar), mm::FromU8(line.substr(bar + 1))});
    }
  }

  // The disc to open (chosen with its button), else an empty path. superstars: with its "Superstars" button.
  fs::path Draw(bool& superstars) {
    fs::path open;
    ImGui::TextWrapped("%s", T("Vos autres jeux de catch, ajoutés une fois : l'image du disque (Xbox 360 ou PS2) ou le "
                               "dossier du jeu. Rien n'est copié et vos fichiers ne sont jamais modifiés.",
                               "Your other wrestling games, added once: the disc image (Xbox 360 or PS2) or the game's "
                               "folder. Nothing is copied and your files are never changed."));
    if (ImGui::Button(T("Ajouter un disque (.iso, .bin)...", "Add a disc (.iso, .bin)..."))) {
      const fs::path p = PickFile(hwnd_, L"ISO, BIN\0*.iso;*.bin\0", L"", false);
      if (!p.empty()) status_ = Add(p) ? T("Jeu ajouté.", "Game added.") : NotAGame();
    }
    ImGui::SameLine();
    if (ImGui::Button(T("Ajouter un dossier de jeu...", "Add a game folder..."))) {
      const fs::path p = PickFolder();
      if (!p.empty()) status_ = Add(p) ? T("Jeu ajouté.", "Game added.") : NotAGame();
    }
    ImGui::SameLine();
    if (ImGui::Button(T("Chercher mes jeux dans un dossier...", "Find my games in a folder..."))) {
      const fs::path p = PickFolder();
      if (!p.empty()) status_ = std::to_string(Scan(p)) + T(" jeu(x) ajouté(s).", " game(s) added.");
    }
    int remove = -1;
    for (int i = 0; i < int(list_.size()); ++i) {
      ImGui::PushID(i);
      ImGui::Separator();
      ImGui::TextUnformatted(DiscName(list_[size_t(i)]).c_str());
      ImGui::TextDisabled("%s", mm::U8(list_[size_t(i)].path).c_str());
      if (ImGui::SmallButton(T("Ouvrir ses fichiers", "Open its files"))) {
        open = list_[size_t(i)].path;
        superstars = false;
      }
      const std::string& id = list_[size_t(i)].id;
      if (id.rfind("PS2:", 0) == 0 && ps2_star::GameOf(id.substr(4))) {
        ImGui::SameLine();
        if (ImGui::SmallButton(T("Voir ses catcheurs", "See its superstars"))) {
          open = list_[size_t(i)].path;
          superstars = true;
        }
      }
      ImGui::SameLine();
      if (ImGui::SmallButton(T("Retirer de la liste", "Remove from the list"))) remove = i;
      ImGui::PopID();
    }
    if (remove >= 0) {
      list_.erase(list_.begin() + remove);
      Save();
    }
    return open;
  }

 private:
  static const char* NotAGame() {
    return T("Ni un jeu Xbox 360 ni un jeu PS2 lisible.", "Neither a readable Xbox 360 game nor a PS2 one.");
  }

  bool Add(const fs::path& p) {
    mm::Source s;
    if (!s.Open(p)) return false;
    const std::string id = DiscId(s);
    if (id.empty()) return false;
    for (const Disc& d : list_)
      if (d.path == p) return true;
    list_.push_back({id, p});
    Save();
    return true;
  }

  // Disc images, and folders that hold a game, three levels down: the wrestling games among them.
  int Scan(const fs::path& root) {
    int added = 0;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
      if (it.depth() > 2) {
        it.disable_recursion_pending();
        continue;
      }
      const fs::path p = it->path();
      const bool folder = it->is_directory(ec) && (fs::exists(p / "default.xex", ec) || fs::exists(p / "SYSTEM.CNF", ec));
      const std::string ext = svrmods::Lower(mm::U8(p.extension()));
      if (!folder && ext != ".iso" && ext != ".bin") continue;
      if (folder) it.disable_recursion_pending();
      mm::Source s;
      if (!s.Open(p)) continue;
      const std::string id = DiscId(s), name = svrmods::Lower(mm::U8(p.filename()));
      bool wrestling = false;
      const uint32_t title = s.Title();
      for (const Wrestling& w : kWrestling) wrestling |= title && w.title == title;
      wrestling |= ps2_star::GameOf(s.Ps2Serial()) != nullptr;
      // (other PS2 wrestling games: told by the file's name)
      for (const char* word : {"wwe", "wwf", "wcw", "smackdown", "here comes the pain", "wrestl", "svr", "tna"})
        wrestling |= id.rfind("PS2:", 0) == 0 && name.find(word) != std::string::npos;
      bool known = false;
      for (const Disc& d : list_) known |= d.path == p;
      if (wrestling && !known && Add(p)) ++added;
    }
    return added;
  }

  fs::path PickFolder() {
    fs::path picked;
    Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
    DWORD options = 0;
    Microsoft::WRL::ComPtr<IShellItem> item;
    PWSTR path = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))) &&
        SUCCEEDED(dialog->GetOptions(&options)) &&
        SUCCEEDED(dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM)) &&
        SUCCEEDED(dialog->Show(hwnd_)) && SUCCEEDED(dialog->GetResult(&item)) &&
        SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
      picked = path;
      CoTaskMemFree(path);
    }
    return picked;
  }

  void Save() const {
    std::ofstream f(file_, std::ios::trunc);
    for (const Disc& d : list_) f << d.id << '|' << mm::U8(d.path) << '\n';
  }

  HWND hwnd_;
  std::string& status_;
  fs::path file_;
  std::vector<Disc> list_;
};

}  // namespace
