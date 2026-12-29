// The .svrmod view of the MODS page (included inside launcher.cpp's anonymous namespace; logic in mods.h).
// Texts live here: French key, English, German, Spanish, Italian.
const char* mt(const char* fr) {
  static const char* const kTexts[][5] = {
      {"MODS .SVRMOD", ".SVRMOD MODS", ".SVRMOD-MODS", "MODS .SVRMOD", "MOD .SVRMOD"},
      {"FICHIERS ET LOGO", "FILES AND LOGO", "DATEIEN UND LOGO", "ARCHIVOS Y LOGO", "FILE E LOGO"},
      {"INSTALLER UN MOD…", "INSTALL A MOD…", "MOD INSTALLIEREN…", "INSTALAR UN MOD…", "INSTALLA UN MOD…"},
      {"Aucun mod .svrmod installé.", "No .svrmod mod installed.", "Kein .svrmod-Mod installiert.", "Ningún mod .svrmod instalado.", "Nessun mod .svrmod installato."},
      {"ACTIF", "ON", "AN", "ACTIVO", "ATTIVO"},
      {"INACTIF", "OFF", "AUS", "INACTIVO", "SPENTO"},
      {"SUPPRIMER", "REMOVE", "ENTFERNEN", "ELIMINAR", "RIMUOVI"},
      {"CONFIRMER ?", "CONFIRM?", "SICHER?", "¿SEGURO?", "CONFERMI?"},
      {"fichier illisible", "unreadable file", "Datei nicht lesbar", "archivo ilegible", "file illeggibile"},
      {" changement(s)", " change(s)", " Änderung(en)", " cambio(s)", " modifica/he"},
      {"Mod installé : ", "Mod installed: ", "Mod installiert: ", "Mod instalado: ", "Mod installato: "},
      {"Mod refusé : ", "Mod refused: ", "Mod abgelehnt: ", "Mod rechazado: ", "Mod rifiutato: "},
      {"Mods mis à jour.", "Mods updated.", "Mods aktualisiert.", "Mods actualizados.", "Mod aggiornati."},
      {"Ferme le jeu avant de modifier les mods.", "Close the game before changing mods.", "Schließe das Spiel, bevor du Mods änderst.", "Cierra el juego antes de cambiar los mods.", "Chiudi il gioco prima di modificare i mod."},
      {"Les mods .svrmod demandent un dossier de jeu extrait (pas une image .iso).", ".svrmod mods need an extracted game folder (not an .iso image).", ".svrmod-Mods brauchen einen entpackten Spielordner (kein .iso-Abbild).", "Los mods .svrmod necesitan una carpeta de juego extraída (no una imagen .iso).", "I mod .svrmod richiedono una cartella di gioco estratta (non un'immagine .iso)."},
      {"Choisis d'abord le dossier du jeu (RÉGLAGES).", "Choose the game folder first (SETTINGS).", "Wähle zuerst den Spielordner (EINSTELLUNGEN).", "Elige primero la carpeta del juego (AJUSTES).", "Scegli prima la cartella del gioco (IMPOSTAZIONI)."},
      {" : un fichier que tu as mis toi-même dans mods est déjà là, il est gardé.", ": a file you put in mods yourself is already there, it is kept.", ": Eine selbst in mods gelegte Datei ist schon da, sie bleibt.", ": ya hay un archivo que pusiste tú en mods, se conserva.", ": c'è già un file messo da te in mods, viene mantenuto."},
      {" : laissé de côté, un autre mod change déjà ", ": left out, another mod already changes ", ": ausgelassen, ein anderer Mod ändert schon ", ": omitido, otro mod ya cambia ", ": escluso, un altro mod modifica già "},
      {" : ne convient pas à tes fichiers : ", ": does not fit your game files: ", ": passt nicht zu deinen Spieldateien: ", ": no encaja con tus archivos: ", ": non adatto ai tuoi file: "},
      {" : fichier absent du jeu.", ": file missing from the game.", ": Datei fehlt im Spiel.", ": el archivo no está en el juego.", ": file assente nel gioco."},
      {" : écriture impossible.", ": could not be written.", ": konnte nicht geschrieben werden.", ": no se pudo escribir.", ": impossibile scrivere."},
      {"Fichiers gérés par le lanceur : mods\\.svrmods. Les fichiers du jeu d'origine ne sont jamais modifiés.", "Managed by the launcher in mods\\.svrmods. The original game files are never changed.", "Vom Launcher in mods\\.svrmods verwaltet. Die Originaldateien des Spiels werden nie geändert.", "Gestionados por el lanzador en mods\\.svrmods. Los archivos originales del juego nunca se modifican.", "Gestiti dal launcher in mods\\.svrmods. I file originali del gioco non vengono mai modificati."},
  };
  const int column = opt.language == 4 ? 0 : opt.language == 3 ? 2 : opt.language == 5 ? 3 : opt.language == 6 ? 4 : 1;
  for (const auto& t : kTexts)
    if (std::strcmp(t[0], fr) == 0) return t[column];
  return fr;
}

bool svrmods_view = false;  // the MODS page shows the .svrmod list

// The two buttons that switch between the views; returns true when the .svrmod list was drawn.
bool DrawSvrMods(ImDrawList* d, ImVec2 o, ImVec2 area) {
  static std::vector<svrmods::Info> list;
  static std::vector<svrmods::Problem> problems;
  static std::string message;
  static double refreshed_at = -100;
  static std::string confirm;  // id of the mod whose removal waits for a second click
  static double confirm_until = 0;

  const float right = o.x + area.x - 32;
  ImGui::SetCursorScreenPos({right - 444, o.y + 34});
  if (Tile("view_svr", mt("MODS .SVRMOD"), {216, 34}, svrmods_view, false, 15)) {
    svrmods_view = true;
    refreshed_at = -100;
  }
  ImGui::SetCursorScreenPos({right - 220, o.y + 34});
  if (Tile("view_files", mt("FICHIERS ET LOGO"), {220, 34}, !svrmods_view, false, 15)) svrmods_view = false;
  if (!svrmods_view) return false;

  const fs::path mods = root / L"mods";
  const double now = ImGui::GetTime();
  if (now - refreshed_at > 5.0) {  // each mod is read from its zip: not every frame
    list = svrmods::List(mods);
    refreshed_at = now;
  }
  if (now > confirm_until) confirm.clear();

  // Changing mods rebuilds game archives: not while the game runs, and only from an extracted game folder.
  auto allowed = [&] {
    message.clear();
    problems.clear();
    if ((game_process && WaitForSingleObject(game_process, 0) == WAIT_TIMEOUT) || game::IsRunning())
      message = mt("Ferme le jeu avant de modifier les mods.");
    else if (!HasGame())
      message = mt("Choisis d'abord le dossier du jeu (RÉGLAGES).");
    else if (IsIso(game_data))
      message = mt("Les mods .svrmod demandent un dossier de jeu extrait (pas une image .iso).");
    return message.empty();
  };
  auto deploy = [&] {
    problems = svrmods::Deploy(game_data, mods);
    refreshed_at = -100;
  };

  ImGui::SetCursorScreenPos({o.x + 48, o.y + 104});
  if (Tile("svr_install", mt("INSTALLER UN MOD…"), {300, 42}, false, true, 17) && allowed()) {
    const fs::path file = PickPath(false, false);
    if (!file.empty()) {
      std::string name;
      if (const std::string why = svrmods::Add(mods, file, name); !why.empty()) {
        message = mt("Mod refusé : ") + why;
      } else {
        deploy();
        message = mt("Mod installé : ") + name;
      }
    }
  }

  float y = o.y + 164;
  if (list.empty()) d->AddText(ui_font, 16, {o.x + 48, y}, kMuted, mt("Aucun mod .svrmod installé."));
  // Seven rows fit; the mouse wheel moves through a longer list.
  static int first = 0;
  const int rows = 7;
  if (ImGui::GetIO().MouseWheel != 0.0f) first -= int(ImGui::GetIO().MouseWheel);
  first = std::clamp(first, 0, std::max(0, int(list.size()) - rows));
  for (int i = first; i < int(list.size()) && i < first + rows; ++i) {
    const svrmods::Info m = list[size_t(i)];
    ImGui::PushID(m.id.c_str());
    std::string line = m.name;
    if (!m.version.empty()) line += "  " + m.version;
    if (!m.author.empty()) line += "  -  " + m.author;
    line += m.broken ? std::string("  -  ") + mt("fichier illisible")
                     : "  -  " + std::to_string(m.changes) + mt(" changement(s)");
    d->PushClipRect({o.x + 48, y}, {right - 300, y + 34}, true);
    d->AddText(ui_font, 16, {o.x + 48, y + 8}, m.on && !m.broken ? kWhite : kMuted, line.c_str());
    d->PopClipRect();
    ImGui::SetCursorScreenPos({right - 284, y});
    if (Tile("toggle", m.on ? mt("ACTIF") : mt("INACTIF"), {130, 32}, m.on, false, 14) && allowed()) {
      svrmods::SetOn(m, !m.on);
      deploy();
      message = mt("Mods mis à jour.");
    }
    ImGui::SetCursorScreenPos({right - 146, y});
    if (Tile("remove", confirm == m.id ? mt("CONFIRMER ?") : mt("SUPPRIMER"), {146, 32}, false, false, 14) && allowed()) {
      if (confirm == m.id) {
        confirm.clear();
        svrmods::Remove(m);
        deploy();
        message = mt("Mods mis à jour.");
      } else {
        confirm = m.id;
        confirm_until = now + 4.0;
      }
    }
    ImGui::PopID();
    y += 38;
  }

  float py = o.y + area.y - 112;
  if (!message.empty()) d->AddText(ui_font, 16, {o.x + 48, py}, kGold, message.c_str(), nullptr, area.x - 96);
  py += 24;
  for (size_t i = 0; i < problems.size() && i < 3; ++i) {
    const svrmods::Problem& p = problems[i];
    std::string text = p.text;
    switch (p.kind) {
      case svrmods::Problem::kPlayerFile: text += mt(" : un fichier que tu as mis toi-même dans mods est déjà là, il est gardé."); break;
      case svrmods::Problem::kOverlap: text += mt(" : laissé de côté, un autre mod change déjà ") + p.detail; break;
      case svrmods::Problem::kBuild: text += mt(" : ne convient pas à tes fichiers : ") + p.detail; break;
      case svrmods::Problem::kMissingGameFile: text += mt(" : fichier absent du jeu."); break;
      case svrmods::Problem::kWrite: text += mt(" : écriture impossible."); break;
      case svrmods::Problem::kBrokenMod: text += " : " + p.detail; break;
    }
    d->PushClipRect({o.x + 48, py}, {right, py + 20}, true);
    d->AddText(ui_font, 14, {o.x + 48, py}, IM_COL32(255, 150, 90, 255), text.c_str());
    d->PopClipRect();
    py += 20;
  }
  d->AddText(ui_font, 13, {o.x + 48, o.y + area.y - 22}, kMuted,
             mt("Fichiers gérés par le lanceur : mods\\.svrmods. Les fichiers du jeu d'origine ne sont jamais modifiés."));
  return true;
}
