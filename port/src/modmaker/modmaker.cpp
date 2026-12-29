// WWE 2K15 Mod Maker ("WWE 2K15 Mod Maker.exe", next to the game): change a superstar's pictures, signs and video
// (superstar_page.h), or look inside the game's archives (.pac), export and replace; then install the result as a mod
// or save it as a .svrmod to share (mod_core.h: only the author's own data travels). The game's files are never
// written. Mods are installed as the launcher's MODS page does it (launcher/mods.h), which also switches them off and
// removes them. Parity with WWE '12 PC's Mod Maker is the target: docs/MOD_MAKER_PLAN.md.
//
// The archive browser follows WWE '12 PC's Mod Maker (pac_page.h), itself based on Kaiko's SvR 2011 Mod Maker
// (https://github.com/KaikoClanworth1/wwe-svr2011-pc, MIT); svrfmt/ is Kaiko's code.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <d3d11.h>
#include <dxgi.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#include <objbase.h>
#include <wrl/client.h>

#include <algorithm>
#include <cctype>
#include <memory>
#include <unordered_map>

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#include "../launcher/mods.h"
#include "doctor.h"
#include "gpu_dds.h"
#include "mod_core.h"
#include "source.h"
#include "look.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;
using mm::Bytes;

namespace {

ComPtr<ID3D11Device> g_device;
ComPtr<ID3D11DeviceContext> g_context;
ComPtr<IDXGISwapChain> g_swapchain;
ComPtr<ID3D11RenderTargetView> g_rtv;
UINT g_resize_w = 0, g_resize_h = 0;
bool g_fr = false;

const char* T(const char* fr, const char* en) { return g_fr ? fr : en; }

// Any picture the games use: ours, TGA, or through the graphics card.
bool Picture2D(const Bytes& data, svrfmt::Image& img) {
  return svrfmt::DdsDecode(data, img) || media::TgaDecode(data, img) || gpu_dds::Decode(g_device.Get(), data, img);
}

// ---------------------------------------------------------------- folders

struct Folders {
  fs::path root, game, mods;
};

fs::path ExeFolder() {
  wchar_t buf[32768];
  const DWORD n = GetModuleFileNameW(nullptr, buf, DWORD(std::size(buf)));
  return fs::path(std::wstring(buf, n)).parent_path();
}

// The game folder the launcher uses (launcher-settings.txt, first line), else game\ beside the exe.
Folders FindFolders() {
  Folders f;
  f.root = ExeFolder();
  f.mods = f.root / L"mods";
  std::error_code ec;
  std::ifstream in(f.root / L"launcher-settings.txt", std::ios::binary);
  std::string line;
  if (std::getline(in, line)) {
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
    const fs::path p = mm::FromU8(line);
    if (!line.empty() && fs::is_directory(p / L"pac", ec)) f.game = p;
  }
  if (f.game.empty() && fs::is_directory(f.root / L"game" / L"pac", ec)) f.game = f.root / L"game";
  return f;
}

fs::path PickFile(HWND owner, const wchar_t* filter, const std::wstring& suggested, bool save,
                  const wchar_t* ext = nullptr) {
  wchar_t path[2048]{};
  wcsncpy_s(path, suggested.c_str(), _TRUNCATE);
  OPENFILENAMEW of{};
  of.lStructSize = sizeof(of);
  of.hwndOwner = owner;
  of.lpstrFilter = filter;
  of.lpstrFile = path;
  of.nMaxFile = DWORD(std::size(path));
  of.lpstrDefExt = ext;
  of.Flags = OFN_NOCHANGEDIR | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
  const BOOL ok = save ? GetSaveFileNameW(&of) : GetOpenFileNameW(&of);
  return ok ? fs::path(path) : fs::path();
}

std::wstring SafeName(const std::string& s) {
  std::wstring w;
  for (const unsigned char c : s) w += std::isalnum(c) ? wchar_t(c) : L'_';
  return w.empty() ? L"mod" : w;
}

std::string Human(size_t b) {
  char s[32];
  if (b >= (1u << 20)) snprintf(s, sizeof(s), "%.1f MB", b / 1048576.0);
  else if (b >= 1024) snprintf(s, sizeof(s), "%.1f KB", b / 1024.0);
  else snprintf(s, sizeof(s), "%zu B", b);
  return s;
}

ComPtr<ID3D11ShaderResourceView> Upload(const svrfmt::Image& img) {
  D3D11_TEXTURE2D_DESC td{};
  td.Width = UINT(img.w);
  td.Height = UINT(img.h);
  td.MipLevels = 1;
  td.ArraySize = 1;
  td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  td.SampleDesc.Count = 1;
  td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  const D3D11_SUBRESOURCE_DATA init{img.rgba.data(), UINT(img.w * 4), 0};
  ComPtr<ID3D11Texture2D> t;
  ComPtr<ID3D11ShaderResourceView> view;
  if (img.w > 0 && SUCCEEDED(g_device->CreateTexture2D(&td, &init, &t)))
    g_device->CreateShaderResourceView(t.Get(), nullptr, &view);
  return view;
}

}  // namespace

#include "superstar_page.h"
#include "pictures_page.h"
#include "discs_page.h"
#include "ps2_page.h"

namespace {

// ---------------------------------------------------------------- the window

enum class Page { kHome, kSuperstar, kPictures, kFiles, kDiscs, kPs2, kMods, kHelp };

class App {
 public:
  explicit App(HWND hwnd)
      : hwnd_(hwnd), folders_(FindFolders()), star_(hwnd, folders_, changes_, videos_, status_, copied_),
        screens_(hwnd, folders_, changes_, status_, copied_), discs_(hwnd, status_), ps2_(hwnd, status_, copied_) {
    discs_.Load(folders_.root / L"modmaker_discs.txt");
    ListFiles();
  }

  // ("--page N" on the command line, to open straight on a page: screenshots)
  void Open(int page) { page_ = Page(std::clamp(page, 0, int(Page::kHelp))); }
  void OpenSet(int set) { screens_.Choose(set); }

  void Draw() {
    const ImVec2 o = ImGui::GetCursorScreenPos(), area = ImGui::GetContentRegionAvail();
    look::Header(ImGui::GetWindowDrawList(), {o.x + 24, o.y + 14},
                 T("CRÉEZ VOS MODS  ·  VOTRE JEU N'EST JAMAIS MODIFIÉ", "MAKE YOUR MODS  ·  YOUR GAME IS NEVER CHANGED"));
    ImGui::SetCursorScreenPos({o.x + 24, o.y + 88});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::BeginChild("rail", ImVec2(230, area.y - 88 - 34));
    const std::pair<Page, const char*> pages[] = {{Page::kHome, T("ACCUEIL", "HOME")},
                                                  {Page::kSuperstar, T("CATCHEUR", "SUPERSTAR")},
                                                  {Page::kPictures, T("IMAGES DU JEU", "GAME PICTURES")},
                                                  {Page::kFiles, T("FICHIERS DES JEUX", "GAME FILES")},
                                                  {Page::kDiscs, T("MES DISQUES DE JEUX", "MY GAME DISCS")},
                                                  {Page::kPs2, T("CATCHEURS PS2", "PS2 SUPERSTARS")},
                                                  {Page::kMods, T("MES MODS", "MY MODS")},
                                                  {Page::kHelp, T("AIDE", "HELP")}};
    for (const auto& [page, label] : pages)
      if (look::Tile(label, label, ImVec2(220, 42), page_ == page)) page_ = page;
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::SetCursorScreenPos({o.x + 270, o.y + 88});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22, 18));
    ImGui::BeginChild("page", ImVec2(area.x - 270 - 24, area.y - 88 - 34), ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();
    for (const auto& [page, label] : pages)
      if (page == page_ && page != Page::kHome) look::Title(label);
    if (!status_.empty()) ImGui::TextWrapped("%s", status_.c_str());
    if (!changes_.empty() || !videos_.empty()) ChangesPanel();
    switch (page_) {
      case Page::kHome: Home(); break;
      case Page::kSuperstar: star_.Draw(); break;
      case Page::kPictures: screens_.Draw(); break;
      case Page::kFiles: Files(); break;
      case Page::kDiscs: {
        bool superstars = false;
        if (const fs::path at = discs_.Draw(superstars); !at.empty()) {
          if (!superstars) {
            OpenGame(at, mm::U8(at.filename()));
            page_ = Page::kFiles;
          } else if (ps2_.Open(at)) {
            page_ = Page::kPs2;
          } else {
            status_ = T("Ce disque n'est pas lisible.", "This disc could not be read.");
          }
        }
        break;
      }
      case Page::kPs2: ps2_.Draw(); break;
      case Page::kMods: Mods(); break;
      case Page::kHelp: Help(); break;
    }
    ImGui::EndChild();
  }

 private:
  struct Picture {
    std::string name, info;
    Bytes dds;
    ComPtr<ID3D11ShaderResourceView> view;
    int w = 0, h = 0, index = -1;  // index in a texture bundle, -1: the entry itself
  };

  void ListFiles() {
    files_.clear();
    if (other_) {
      for (const auto& f : source_.files()) {
        const size_t n = f.path.size();
        if (n > 4 && _stricmp(f.path.c_str() + n - 4, ".pac") == 0) files_.push_back(f.path);
      }
      return;
    }
    if (folders_.game.empty()) return;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(folders_.game / L"pac", ec), end; !ec && it != end; it.increment(ec))
      if (it->is_regular_file(ec) && _wcsicmp(it->path().extension().c_str(), L".pac") == 0)
        files_.push_back(mm::U8(it->path().lexically_relative(folders_.game)));
    std::sort(files_.begin(), files_.end());
  }

  void Home() {
    look::Title(T("QUE VOULEZ-VOUS FAIRE ?", "WHAT DO YOU WANT TO DO?"));
    if (folders_.game.empty())
      ImGui::TextWrapped("%s", T("Jeu introuvable. Placez le Mod Maker à côté du jeu et choisissez votre dossier de "
                                 "jeu dans le launcher.",
                                 "Game not found. Put the Mod Maker next to the game and pick your game folder in the "
                                 "launcher."));
    else
      ImGui::TextColored(ImVec4(.43f, .78f, .31f, 1), "%s", T("Fichiers du jeu trouvés.", "Game files found."));
    const struct {
      Page page;
      const char *title, *what;
    } cards[] = {
        {Page::kSuperstar, T("CHANGER UN CATCHEUR", "CHANGE A SUPERSTAR"),
         T("Ses portraits, son icône, ses pancartes et sa vidéo d'entrée.", "Portraits, icon, signs and entrance video.")},
        {Page::kPictures, T("CHANGER LES IMAGES", "CHANGE THE PICTURES"),
         T("Menu, logos des shows, arènes, écrans de chargement.", "Menu, show logos, arenas, loading screens.")},
        {Page::kDiscs, T("MES AUTRES JEUX", "MY OTHER GAMES"),
         T("Ouvrez vos disques PS2 et Xbox 360 et copiez leurs images.", "Open your PS2 and Xbox 360 discs.")},
        {Page::kMods, T("MES MODS", "MY MODS"),
         T("Activez, supprimez et vérifiez les mods installés.", "Switch, remove and check installed mods.")}};
    const float w = (ImGui::GetContentRegionAvail().x - 16) / 2;
    for (int i = 0; i < 4; ++i) {
      if (i % 2) ImGui::SameLine(0, 16);
      if (look::Tile(cards[i].title, cards[i].title, ImVec2(w - 4, 108), false, cards[i].what)) page_ = cards[i].page;
    }
    ImGui::Dummy(ImVec2(0, 10));
    if (ImGui::Button(T("Installer un mod (.svrmod)...", "Install a mod (.svrmod)..."))) InstallMod();
    ImGui::SameLine();
    if (ImGui::Button(T("Ouvrir le dossier mods", "Open the mods folder"))) {
      std::error_code ec;
      fs::create_directories(folders_.mods, ec);
      ShellExecuteW(hwnd_, L"open", folders_.mods.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
  }

  // The installed mods: on / off / remove, and what is wrong with them.
  void Mods() {
    if (folders_.game.empty()) return;
    if (!mods_listed_) {
      mods_ = svrmods::List(folders_.mods);
      mods_listed_ = true;
    }
    if (ImGui::Button(T("Installer un mod (.svrmod)...", "Install a mod (.svrmod)..."))) InstallMod();
    ImGui::SameLine();
    if (ImGui::Button(T("Vérifier les mods", "Check the mods"))) {
      findings_ = doctor::Check(folders_.game, folders_.mods);
      checked_ = true;
    }
    if (mods_.empty()) ImGui::TextDisabled("%s", T("Aucun mod installé.", "No mod installed."));
    for (const auto& m : mods_) {
      ImGui::PushID(m.id.c_str());
      bool on = m.on;
      if (ImGui::Checkbox("##on", &on) && GameClosed()) {
        svrmods::SetOn(m, on);
        Deploy(T("Fait.", "Done."));
      }
      ImGui::SameLine();
      ImGui::Text("%s  %s  %s  (%zu)", m.name.c_str(), m.version.c_str(), m.author.c_str(), m.changes);
      ImGui::SameLine();
      if (ImGui::SmallButton(T("Supprimer", "Remove"))) ImGui::OpenPopup("remove");
      if (ImGui::BeginPopup("remove")) {
        if (ImGui::Button(T("Oui, supprimer ce mod", "Yes, remove this mod")) && GameClosed()) {
          svrmods::Remove(m);
          Deploy(T("Mod supprimé.", "Mod removed."));
          ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
      }
      ImGui::PopID();
    }
    if (!checked_) return;
    ImGui::SeparatorText(T("Vérification", "Check"));
    if (findings_.empty()) ImGui::TextUnformatted(T("Rien à signaler.", "Nothing to report."));
    for (const auto& f : findings_) ImGui::TextWrapped("%s", Say(f).c_str());
  }

  std::string Say(const doctor::Finding& f) const {
    switch (f.kind) {
      case doctor::Finding::kBroken:
        return f.mod + T(" : fichier illisible, supprimez-le et réinstallez-le (", ": unreadable, remove it and install it again (") + f.detail + ")";
      case doctor::Finding::kMissing:
        return f.mod + T(" : votre jeu n'a pas le fichier ", ": your game doesn't have the file ") + f.what;
      case doctor::Finding::kDoesNotFit:
        return f.mod + T(" : ne convient pas à vos fichiers : ", ": does not fit your game files: ") + f.detail;
      case doctor::Finding::kOverlap:
        return f.mod + T(" : change la même chose que ", ": changes the same thing as ") + f.detail + " (" + f.what +
               T("). Désactivez l'un des deux.", "). Switch one of them off.");
      case doctor::Finding::kOwnFile:
        return f.what + T(" : un fichier mis à la main dans « mods » passe devant les mods.",
                          ": a file put in \"mods\" by hand takes the mods' place.");
      case doctor::Finding::kVideoSize:
        return f.mod + T(" : vidéo en ", ": video is ") + f.detail + T(" au lieu de 320 x 320.", " instead of 320 x 320.");
      default:
        return f.what + T(" : pas encore dans le jeu, désactivez puis réactivez le mod.",
                          ": not in the game yet, switch the mod off and on again.");
    }
  }

  void Help() {
    ImGui::SeparatorText(T("On ne peut rien casser", "You cannot break anything"));
    ImGui::TextWrapped("%s", T("Le jeu d'origine n'est jamais modifié : les changements vont dans le dossier « mods ». "
                               "Désactivez le mod dans le launcher et tout revient comme avant.",
                               "The original game is never changed: changes go into the \"mods\" folder. Switch the "
                               "mod off in the launcher and everything is as before."));
    ImGui::SeparatorText(T("Images", "Pictures"));
    ImGui::TextWrapped("%s", T("PNG, JPG, BMP ou DDS. Chaque image garde sa place dans les fichiers du jeu : si la "
                               "vôtre est très détaillée, le Mod Maker la simplifie un peu pour qu'elle tienne.",
                               "PNG, JPG, BMP or DDS. Each picture keeps its place in the game's files: if yours is very "
                               "detailed, the Mod Maker simplifies it a little so that it fits."));
    ImGui::SeparatorText(T("Partager", "Sharing"));
    ImGui::TextWrapped("%s", T("« Enregistrer en .svrmod » fait un fichier qui ne contient que vos images et vidéos, "
                               "aucune donnée du jeu.",
                               "\"Save as .svrmod\" makes a file holding only your pictures and videos, no game data."));
    ImGui::SeparatorText(T("Crédits", "Credits"));
    ImGui::TextWrapped("%s", T("D'après le Mod Maker de WWE SmackDown vs. Raw 2011 PC de Kaiko (licence MIT), dont les "
                               "lecteurs d'archives sont repris. LZX : libmspack (LGPL 2.1).",
                               "After Kaiko's Mod Maker for WWE SmackDown vs. Raw 2011 PC (MIT licence), whose archive "
                               "readers are used. LZX: libmspack (LGPL 2.1)."));
  }

  // Another game's folder or disc image, to look into.
  void OpenGame(const fs::path& at, const std::string& name) {
    other_ = true;
    CloseArchive();
    status_ = source_.Open(at) ? std::string() : T("Rien à lire dans ce jeu.", "Nothing to read in this game.");
    source_name_ = name;
    ListFiles();
  }

  // A game to look into: this one (archives can be changed), or another the player owns (read only).
  void Sources() {
    if (ImGui::RadioButton(T("Ce jeu (2K15)", "This game (2K15)"), !other_) && other_) {
      other_ = false;
      CloseArchive();
      ListFiles();
    }
    ImGui::SameLine();
    if (ImGui::RadioButton(T("Un autre jeu de catch", "Another wrestling game"), other_) && !other_) {
      other_ = true;
      CloseArchive();
      ListFiles();
    }
    if (!other_) return;
    ImGui::SameLine();
    if (ImGui::Button(T("Choisir le jeu...", "Choose the game..."))) {
      const fs::path at = PickFile(hwnd_,
                                   L"Image .iso / .bin, default.xex, SYSTEM.CNF, programme du jeu\0"
                                   L"*.iso;*.bin;default.xex;SYSTEM.CNF;*.exe\0*.*\0*.*\0",
                                   L"", false);
      if (!at.empty()) {
        const bool image = _wcsicmp(at.extension().c_str(), L".iso") == 0 || _wcsicmp(at.extension().c_str(), L".bin") == 0;
        OpenGame(image ? at : at.parent_path(), mm::U8(image ? at.filename() : at.parent_path().filename()));
      }
    }
    if (!source_name_.empty()) {
      ImGui::SameLine();
      ImGui::TextDisabled("%s  (%s)", source_name_.c_str(), T("lecture seule", "read only"));
    }
    OtherFiles();
  }

  // The other game's videos, sounds and loose pictures, to copy out.
  void OtherFiles() {
    if (source_.files().empty() || !ImGui::CollapsingHeader(T("Vidéos, sons et images de ce jeu", "This game's videos, sounds and pictures")))
      return;
    ImGui::InputTextWithHint("##media", T("Chercher", "Search"), media_filter_, sizeof(media_filter_));
    ImGui::BeginChild("media", ImVec2(0, 220), ImGuiChildFlags_Borders);
    int shown = 0;
    for (const auto& f : source_.files()) {
      static const char* kinds[] = {".bk2", ".bik", ".pck", ".yaf", ".xwb", ".adx", ".afs", ".wem", ".bnk", ".mp4", ".sfd", ".dds", ".jpg", ".png"};
      const size_t dot = f.path.rfind('.');
      if (dot == std::string::npos ||
          std::none_of(std::begin(kinds), std::end(kinds),
                       [&](const char* k) { return _stricmp(f.path.c_str() + dot, k) == 0; }) ||
          f.path.find(media_filter_) == std::string::npos)
        continue;
      if (++shown > 400) break;
      ImGui::PushID(shown);
      if (ImGui::SmallButton(T("Copier...", "Copy..."))) CopyOut(f);
      ImGui::SameLine();
      ImGui::Text("%s  %s", f.path.c_str(), Human(size_t(f.size)).c_str());
      ImGui::PopID();
    }
    ImGui::EndChild();
  }

  void CopyOut(const mm::Source::File& f) {
    const std::string name = f.path.substr(f.path.rfind('/') + 1);
    const fs::path to = PickFile(hwnd_, L"*.*\0*.*\0", mm::FromU8(name).wstring(), true);
    if (to.empty()) return;
    Bytes data;
    status_ = source_.Read(f, data, 1ull << 30) && mm::WriteAll(to, data) ? T("Copié.", "Copied.")
                                                                         : T("Échec de la copie.", "Copy failed.");
  }

  void CloseArchive() {
    archive_.reset();
    selected_.clear();
    pictures_.clear();
    containers_.clear();
    pac_.clear();
  }

  void Files() {
    Sources();
    Toolbar();
    if (!archive_) return;
    ImGui::Text("%s  (%s, %s)%s", pac_.c_str(), archive_->format.c_str(), Human(archive_->original.size()).c_str(),
                modded_ ? T("  - version du mod", "  - modded version") : "");
    const float tree_w = std::max(320.0f, ImGui::GetContentRegionAvail().x * 0.42f);
    ImGui::BeginChild("tree", ImVec2(tree_w, 0), ImGuiChildFlags_Borders);
    Tree(archive_->root, "");
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("details", ImVec2(0, 0), ImGuiChildFlags_Borders);
    Details();
    ImGui::EndChild();
  }

  void Toolbar() {
    if (other_ && source_.files().empty()) return;
    if (!other_ && folders_.game.empty()) {
      ImGui::TextWrapped("%s", T("Jeu introuvable. Placez le Mod Maker à côté du jeu et choisissez votre dossier de "
                                 "jeu dans le launcher (les images .iso ne sont pas encore lues ici).",
                                 "Game not found. Keep the Mod Maker next to the game and choose your game folder in "
                                 "the launcher (.iso images are not read here yet)."));
      return;
    }
    ImGui::SetNextItemWidth(340);
    if (ImGui::BeginCombo("##pac", pac_.empty() ? T("Ouvrir une archive du jeu...", "Open a game archive...")
                                                : pac_.c_str(), ImGuiComboFlags_HeightLargest)) {
      ImGui::InputTextWithHint("##filter", T("Chercher", "Search"), filter_, sizeof(filter_));
      for (const auto& f : files_)
        if (f.find(filter_) != std::string::npos && ImGui::Selectable(f.c_str(), f == pac_)) Open(f);
      ImGui::EndCombo();
    }
  }

  // Changes not saved yet stay (a mod may change several archives): they are shown again here.
  void Open(const std::string& pac, bool keep_status = false) {
    archive_.reset();
    selected_.clear();
    pictures_.clear();
    containers_.clear();
    if (!keep_status) status_.clear();
    pac_ = pac;
    Bytes file;
    bool read = false;
    if (other_) {
      modded_ = false;
      for (const auto& f : source_.files())
        if (f.path == pac) read = source_.Read(f, file);
    } else {
      const fs::path from = mm::Current(folders_.game, folders_.mods, pac);
      modded_ = from != folders_.game / mm::FromU8(pac);
      read = mm::ReadAll(from, file);
    }
    auto a = std::make_unique<svrfmt::Archive>();
    std::string why;
    if (!read || !svrfmt::ArchiveOpen(file, *a, &why)) {
      status_ = std::string(T("Archive illisible : ", "Unreadable archive: ")) + pac + " " + why;
      return;
    }
    archive_ = std::move(a);
    for (const auto& change : changes_)
      if (!other_ && change.pac == pac)
        if (const std::string e = mm::Apply(*archive_, change); !e.empty()) status_ = e;
  }

  static bool LooksLikeContainer(const svrfmt::ArcNode& n) {
    const std::string k = svrfmt::ArchiveKindOf(n);
    return k == "PACH" || k == "EPAC" || k == "EPK8" || k == "SHDC" || k == "HSPC";
  }

  void Tree(svrfmt::ArcNode& n, const std::string& path) {
    for (size_t i = 0; i < n.kids.size(); ++i) {
      svrfmt::ArcNode& k = n.kids[i];
      const std::string here = path.empty() ? std::to_string(i) : path + "/" + std::to_string(i);
      ImGui::PushID(int(i));
      // Looked up once: finding out unpacks the entry, too slow to do every frame.
      auto known = containers_.find(here);
      if (known == containers_.end())
        known = containers_.emplace(here, k.kind != svrfmt::ArcKind::Leaf || (!k.parsed && LooksLikeContainer(k))).first;
      const bool container = known->second;
      ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
      if (!container) flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
      if (selected_ == here) flags |= ImGuiTreeNodeFlags_Selected;
      const bool open = ImGui::TreeNodeEx("n", flags, "%s   %s", mm::Label(k).c_str(), Human(k.stored.size()).c_str());
      if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) Select(here);
      if (container && open) {
        if (!k.parsed) svrfmt::ArchiveExpand(k);
        Tree(k, here);
        ImGui::TreePop();
      }
      ImGui::PopID();
    }
  }

  void Select(const std::string& path) {
    selected_ = path;
    pictures_.clear();
    text_.clear();
    svrfmt::ArcNode* n = mm::Find(*archive_, path);
    if (!n) return;
    label_ = mm::Label(*n);
    data_ = svrfmt::ArchiveData(*n);
    kind_ = svrfmt::ArchiveKindOf(*n);
    container_ = n->kind != svrfmt::ArcKind::Leaf || LooksLikeContainer(*n);
    if (kind_ == "DDS") {
      AddPicture(label_, data_, -1);
    } else if (kind_ == "textures") {
      std::vector<svrfmt::BundleTexture> list;
      if (svrfmt::BundleRead(data_, list))
        for (size_t i = 0; i < list.size(); ++i) AddPicture(list[i].name, list[i].data, int(i));
    } else if (svrfmt::Image tga; media::TgaDecode(data_, tga)) {
      AddPicture(label_, data_, -1);
    } else if (kind_ == "text") {
      text_.assign(data_.begin(), data_.begin() + std::min<size_t>(data_.size(), 64 * 1024));
    }
  }

  void AddPicture(const std::string& name, const Bytes& dds, int index) {
    Picture p;
    p.name = name;
    p.dds = dds;
    p.index = index;
    svrfmt::DdsInfo info;
    if (svrfmt::DdsInfoOf(dds, info)) {
      static const char* formats[] = {"DXT1", "DXT3", "DXT5", "ARGB", "?", "ARGB 4444"};
      p.info = std::to_string(info.w) + " x " + std::to_string(info.h) + "  " + formats[int(info.format)];
    }
    svrfmt::Image img;
    if (Picture2D(dds, img) && img.w > 0) {
      p.view = Upload(img);
      p.w = img.w;
      p.h = img.h;
    }
    pictures_.push_back(std::move(p));
  }

  // Kept for the Superstar page's "paste".
  void Copy(const Bytes& data) {
    svrfmt::Image img;
    if (!Picture2D(data, img)) return;
    copied_ = std::move(img);
    status_ = T("Image copiée : collez-la sur la page Catcheur.", "Picture copied: paste it on the Superstar page.");
  }

  void Export(const std::string& name, const Bytes& data, const wchar_t* ext) {
    const fs::path to = PickFile(hwnd_, L"*.*\0*.*\0", SafeName(name) + ext, true);
    if (to.empty()) return;
    status_ = mm::WriteAll(to, data) ? T("Exporté.", "Exported.") : T("Échec de l'export.", "Export failed.");
  }

  // The new data for the selected entry (or one of its pictures), shown at once and remembered for the mod.
  void Replace(int picture, const Bytes& old) {
    const fs::path from =
        picture >= 0 || kind_ == "DDS"
            ? PickFile(hwnd_, L"PNG, JPG, BMP, DDS\0*.png;*.jpg;*.jpeg;*.bmp;*.dds\0", L"", false)
            : PickFile(hwnd_, L"*.*\0*.*\0", L"", false);
    if (from.empty()) return;
    mm::Change c{pac_, selected_, label_, picture, {}};
    std::string why;
    if (picture >= 0 || kind_ == "DDS") why = mm::MakeDds(old, from, c.data);
    else if (!mm::ReadAll(from, c.data)) why = "can't read the file";
    if (why.empty()) why = mm::Apply(*archive_, c);
    if (!why.empty()) {
      status_ = why;
      return;
    }
    const auto same = std::find_if(changes_.begin(), changes_.end(), [&](const mm::Change& x) {
      return x.pac == c.pac && x.node == c.node && x.picture == c.picture;
    });
    if (same != changes_.end()) *same = std::move(c);
    else changes_.push_back(std::move(c));
    status_ = T("Remplacé (pas encore dans le jeu).", "Replaced (not in the game yet).");
    containers_.clear();
    Select(std::string(selected_));
  }

  void Details() {
    if (selected_.empty()) {
      ImGui::TextDisabled("%s", T("Choisissez une entrée à gauche.", "Choose an entry on the left."));
      return;
    }
    ImGui::Text("%s", label_.c_str());
    ImGui::TextDisabled("%s  -  %s", kind_.c_str(), Human(data_.size()).c_str());
    int replace = -2;  // -2: nothing; -1: the entry; 0+: a picture of the list
    Bytes old;
    if (ImGui::Button(T("Exporter...", "Export...")))
      Export(pac_ + "_" + label_, data_, kind_ == "DDS" ? L".dds" : kind_ == "text" ? L".txt" : L".bin");
    if (!other_ && !container_ && kind_ != "textures") {
      ImGui::SameLine();
      if (ImGui::Button(T("Remplacer...", "Replace..."))) replace = -1, old = data_;
    }
    ImGui::Separator();
    for (size_t i = 0; i < pictures_.size(); ++i) {
      Picture& p = pictures_[i];
      ImGui::PushID(int(i));
      ImGui::Text("%s  %s", p.name.c_str(), p.info.c_str());
      if (p.index >= 0) {
        ImGui::SameLine();
        if (ImGui::SmallButton(T("Exporter", "Export"))) Export(p.name, p.dds, L".dds");
        ImGui::SameLine();
        if (!other_ && ImGui::SmallButton(T("Remplacer", "Replace"))) replace = p.index, old = p.dds;
      }
      if (p.view) {
        if (ImGui::SmallButton(T("Copier l'image", "Copy the picture"))) Copy(p.dds);
      }
      if (p.view) {
        const float scale = std::min(1.0f, std::min(ImGui::GetContentRegionAvail().x, 512.0f) / float(p.w));
        ImGui::Image((ImTextureID)reinterpret_cast<intptr_t>(p.view.Get()), ImVec2(p.w * scale, p.h * scale));
      } else {
        ImGui::TextDisabled("%s", T("(aperçu impossible)", "(no preview)"));
      }
      ImGui::PopID();
    }
    if (!text_.empty()) ImGui::TextUnformatted(text_.c_str(), text_.c_str() + text_.size());
    if (replace != -2) Replace(replace, old);  // (after the list: replacing rebuilds it)
  }

  void ChangesPanel() {
    ImGui::SeparatorText(T("Changements", "Changes"));
    for (const auto& c : changes_)
      ImGui::BulletText("%s : %s%s", c.pac.c_str(), c.label.c_str(),
                        c.picture >= 0 ? (" #" + std::to_string(c.picture)).c_str() : "");
    for (const auto& f : videos_) ImGui::BulletText("%s", f.path.c_str());
    if (page_ == Page::kFiles && archive_ && archive_->xcompress)
      ImGui::TextDisabled("%s", T("Archive compressée : sa réécriture n'est pas encore confirmée en jeu.",
                                  "Compressed archive: writing it back is not confirmed in game yet."));
    ImGui::SetNextItemWidth(220);
    ImGui::InputTextWithHint("##name", T("Nom du mod", "Mod name"), name_, sizeof(name_));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(160);
    ImGui::InputTextWithHint("##author", T("Auteur (facultatif)", "Author (optional)"), author_, sizeof(author_));
    ImGui::BeginDisabled(!name_[0]);
    if (ImGui::Button(T("Installer le mod dans le jeu", "Install the mod in the game"))) PutInGame();
    ImGui::SameLine();
    if (ImGui::Button(T("Enregistrer en .svrmod...", "Save as .svrmod..."))) SaveMod();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button(T("Tout annuler", "Undo all"))) {
      changes_.clear();
      videos_.clear();
      star_.Forget();
      screens_.Forget();
      status_.clear();
      if (archive_) Open(std::string(pac_));
    }
    ImGui::Separator();
  }

  mm::Mod CurrentMod() const {
    mm::Mod m;
    m.name = name_;
    m.author = author_;
    m.version = "1.0";
    for (const unsigned char c : m.name) m.id += std::isalnum(c) ? char(std::tolower(c)) : '_';
    m.changes = changes_;
    m.files = videos_;
    return m;
  }

  void SaveMod() {
    const mm::Mod m = CurrentMod();
    // Checked first: a mod that can't be installed isn't worth saving.
    std::map<std::string, std::vector<mm::Change>> by_pac;
    for (const auto& c : changes_) by_pac[c.pac].push_back(c);
    for (const auto& [pac, list] : by_pac) {
      Bytes current, out;
      if (!mm::ReadAll(mm::Current(folders_.game, folders_.mods, pac), current)) {
        status_ = T("Lecture impossible.", "Could not read the archive.");
        return;
      }
      if (const std::string why = mm::Build(current, list, out); !why.empty()) {
        status_ = pac + ": " + why;
        return;
      }
    }
    const fs::path to = PickFile(hwnd_, L"Mods (*.svrmod)\0*.svrmod\0", SafeName(m.name), true, L"svrmod");
    if (to.empty()) return;
    status_ = mm::WriteAll(to, mm::WriteMod(m)) ? T("Mod enregistré.", "Mod saved.")
                                                : T("Écriture impossible.", "Could not write it.");
  }

  bool GameClosed() {
    if (!game::IsRunning()) return true;
    status_ = T("Fermez le jeu avant de modifier les mods.", "Close the game before changing mods.");
    return false;
  }

  // Rebuilds mods\pac from every installed mod and says what was left out.
  void Deploy(const std::string& done) {
    status_ = done;
    star_.Forget();
    screens_.Forget();
    mods_listed_ = checked_ = false;
    for (const auto& p : svrmods::Deploy(folders_.game, folders_.mods)) {
      std::string text = p.text;
      switch (p.kind) {
        case svrmods::Problem::kPlayerFile:
          text += T(" : un fichier mis à la main dans mods est déjà là, il est gardé.",
                    ": a file put in mods by hand is already there, it is kept.");
          break;
        case svrmods::Problem::kOverlap:
          text += T(" : laissé de côté, un autre mod change déjà ", ": left out, another mod already changes ") + p.detail;
          break;
        case svrmods::Problem::kMissingGameFile:
          text += T(" : fichier absent du jeu.", ": file missing from the game.");
          break;
        case svrmods::Problem::kWrite: text += T(" : écriture impossible.", ": could not be written."); break;
        default: text += ": " + p.detail; break;
      }
      status_ += "\n" + text;
    }
    if (archive_) Open(std::string(pac_), true);
  }

  // The changes as an installed mod. A mod of the same name already there keeps its other changes.
  void PutInGame() {
    if (!GameClosed()) return;
    mm::Mod m = CurrentMod();
    const std::string id = svrmods::FolderName(m.id);
    const fs::path dir = svrmods::ModsOf(folders_.mods) / mm::FromU8(id);
    std::error_code ec;
    mm::Mod old;
    std::string why;
    if (fs::exists(dir / L"mod.svrmod", ec)) {
      if (!svrmods::LoadMod(dir, old, why)) {
        status_ = id + ": " + why;
        return;
      }
      std::vector<mm::Change> all;
      for (auto& o : old.changes)
        if (std::none_of(m.changes.begin(), m.changes.end(), [&](const mm::Change& c) {
              return c.pac == o.pac && c.node == o.node && (c.picture == o.picture || c.picture < 0);
            }))
          all.push_back(std::move(o));
      all.insert(all.end(), m.changes.begin(), m.changes.end());
      m.changes = std::move(all);
      for (auto& o : old.files)
        if (std::none_of(m.files.begin(), m.files.end(), [&](const mm::WholeFile& f) { return f.path == o.path; }))
          m.files.push_back(std::move(o));
    }
    if (!mm::WriteAll(dir / L"mod.svrmod", mm::WriteMod(m))) {
      status_ = T("Écriture impossible.", "Could not write it.");
      return;
    }
    fs::remove(dir / L"disabled", ec);
    Deploy(T("Mod installé. Relancez le jeu pour voir le changement.",
             "Mod installed. Restart the game to see the change."));
  }

  void InstallMod() {
    if (!GameClosed()) return;
    const fs::path from = PickFile(hwnd_, L"Mods (*.svrmod)\0*.svrmod\0", L"", false);
    if (from.empty()) return;
    std::string name;
    if (const std::string why = svrmods::Add(folders_.mods, from, name); !why.empty()) status_ = why;
    else Deploy(std::string(T("Mod installé : ", "Mod installed: ")) + name);
  }

  HWND hwnd_;
  Folders folders_;
  std::vector<std::string> files_;
  std::unique_ptr<svrfmt::Archive> archive_;
  std::vector<mm::Change> changes_;
  std::vector<mm::WholeFile> videos_;
  std::vector<Picture> pictures_;
  std::string pac_, selected_, label_, kind_, text_, status_;
  Bytes data_;
  std::unordered_map<std::string, bool> containers_;  // by node path
  bool modded_ = false, container_ = false;
  char filter_[64] = {}, name_[64] = {}, author_[64] = {};
  svrfmt::Image copied_;  // before star_, which holds it
  mm::Source source_;
  std::string source_name_;
  bool other_ = false;
  char media_filter_[64] = {};
  SuperstarPage star_;
  PicturesPage screens_;
  DiscsPage discs_;
  Ps2Page ps2_;
  std::vector<svrmods::Info> mods_;
  std::vector<doctor::Finding> findings_;
  bool mods_listed_ = false, checked_ = false;
  Page page_ = Page::kHome;
};

// ---------------------------------------------------------------- window

void MakeTarget() {
  ComPtr<ID3D11Texture2D> back;
  g_swapchain->GetBuffer(0, IID_PPV_ARGS(&back));
  if (back) g_device->CreateRenderTargetView(back.Get(), nullptr, &g_rtv);
}

bool MakeDevice(HWND hwnd) {
  DXGI_SWAP_CHAIN_DESC sd{};
  sd.BufferCount = 2;
  sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  sd.OutputWindow = hwnd;
  sd.SampleDesc.Count = 1;
  sd.Windowed = TRUE;
  sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
  const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
  for (const D3D_DRIVER_TYPE type : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP})
    if (SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr, type, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &sd,
                                                &g_swapchain, &g_device, nullptr, &g_context))) {
      MakeTarget();
      return true;
    }
  return false;
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
  if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, w, l)) return 1;
  if (msg == WM_SIZE && w != SIZE_MINIMIZED) {
    g_resize_w = LOWORD(l);
    g_resize_h = HIWORD(l);
    return 0;
  }
  if (msg == WM_DESTROY) {
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(hwnd, msg, w, l);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR command, int) {
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  g_fr = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH;
  WNDCLASSEXW wc{sizeof(wc), CS_CLASSDC, WndProc};
  wc.hInstance = instance;
  wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
  wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));  // the arrow
  wc.lpszClassName = L"WWE2K15ModMaker";
  RegisterClassExW(&wc);
  const HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"WWE 2K15 Mod Maker", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
                                    CW_USEDEFAULT, 1280, 800, nullptr, nullptr, instance, nullptr);
  if (!hwnd || !MakeDevice(hwnd)) {
    MessageBoxW(hwnd, L"Direct3D 11 is not available.", L"WWE 2K15 Mod Maker", MB_ICONERROR);
    return 1;
  }
  { BOOL dark = TRUE; DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark)); }  // (dark title bar)
  ShowWindow(hwnd, SW_SHOWDEFAULT);
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  look::Setup();
  ImGui_ImplWin32_Init(hwnd);
  ImGui_ImplDX11_Init(g_device.Get(), g_context.Get());
  {
    App app(hwnd);
    if (const wchar_t* page = wcsstr(command, L"--page ")) app.Open(_wtoi(page + 7));
    if (const wchar_t* set = wcsstr(command, L"--set ")) app.OpenSet(_wtoi(set + 6));
    for (bool done = false; !done;) {
      MSG msg;
      while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
        if (msg.message == WM_QUIT) done = true;
      }
      if (done) break;
      if (IsIconic(hwnd)) {
        Sleep(100);
        continue;
      }
      if (g_resize_w && g_resize_h) {
        g_rtv.Reset();
        g_swapchain->ResizeBuffers(0, g_resize_w, g_resize_h, DXGI_FORMAT_UNKNOWN, 0);
        g_resize_w = g_resize_h = 0;
        MakeTarget();
      }
      ImGui_ImplDX11_NewFrame();
      ImGui_ImplWin32_NewFrame();
      ImGui::NewFrame();
      const ImGuiViewport* view = ImGui::GetMainViewport();
      ImGui::SetNextWindowPos(view->WorkPos);
      ImGui::SetNextWindowSize(view->WorkSize);
      look::Backdrop(ImGui::GetBackgroundDrawList(), view->Size, float(ImGui::GetTime()));
      ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
      ImGui::Begin("##main", nullptr,
                   ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground);
      ImGui::PopStyleVar();
      app.Draw();
      ImGui::End();
      ImGui::Render();
      const float back[] = {0.035f, 0.035f, 0.04f, 1.0f};
      g_context->OMSetRenderTargets(1, g_rtv.GetAddressOf(), nullptr);
      g_context->ClearRenderTargetView(g_rtv.Get(), back);
      ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
      g_swapchain->Present(1, 0);
    }
  }
  ImGui_ImplDX11_Shutdown();
  ImGui_ImplWin32_Shutdown();
  ImGui::DestroyContext();
  CoUninitialize();
  return 0;
}
