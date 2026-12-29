// SAVES page (included inside launcher.cpp's anonymous namespace): 10 save slots with export / import, Xbox 360
// save import and the backups. The page's own texts live here, the older ones in i18n.h.

// French key, English, German, Spanish, Italian.
const char* st(const char* fr) {
  static const char* const kTexts[][5] = {
      {"Emplacements, export et import de tes parties", "Slots, export and import of your saves", "Speicherplätze, Export und Import deiner Spielstände", "Ranuras, exportación e importación de tus partidas", "Slot, esportazione e importazione delle partite"},
      {"EMPLACEMENTS", "SAVE SLOTS", "SPEICHERPLÄTZE", "RANURAS", "SLOT DI SALVATAGGIO"},
      {"vide", "empty", "leer", "vacía", "vuoto"},
      {"SAUVER ICI", "SAVE HERE", "HIER SPEICH.", "GUARDAR", "SALVA QUI"},
      {"CHARGER", "LOAD", "LADEN", "CARGAR", "CARICA"},
      {"EXPORTER", "EXPORT", "EXPORTIEREN", "EXPORTAR", "ESPORTA"},
      {"CONFIRMER ?", "CONFIRM?", "SICHER?", "¿SEGURO?", "CONFERMI?"},
      {"Clique encore pour confirmer.", "Click again to confirm.", "Zum Bestätigen erneut klicken.", "Haz clic otra vez para confirmar.", "Clicca di nuovo per confermare."},
      {"Sauvegarde actuelle", "Current save", "Aktueller Spielstand", "Partida actual", "Salvataggio attuale"},
      {"IMPORTER UNE SAUVEGARDE", "IMPORT A SAVE", "SPIELSTAND IMPORTIEREN", "IMPORTAR UNA PARTIDA", "IMPORTA UN SALVATAGGIO"},
      {"FICHIER .ZIP", ".ZIP FILE", ".ZIP-DATEI", "ARCHIVO .ZIP", "FILE .ZIP"},
      {"FICHIER XBOX 360", "XBOX 360 FILE", "XBOX-360-DATEI", "ARCHIVO XBOX 360", "FILE XBOX 360"},
      {"DOSSIER XBOX 360", "XBOX 360 FOLDER", "XBOX-360-ORDNER", "CARPETA XBOX 360", "CARTELLA XBOX 360"},
      {"Partie enregistrée dans l'emplacement.", "Game saved to the slot.", "Spielstand im Speicherplatz abgelegt.", "Partida guardada en la ranura.", "Partita salvata nello slot."},
      {"Emplacement chargé. L'ancienne partie est dans les copies de sécurité.", "Slot loaded. The previous game is in the backups.", "Speicherplatz geladen. Der vorige Stand liegt in den Sicherungen.", "Ranura cargada. La partida anterior está en las copias de seguridad.", "Slot caricato. La partita precedente è nei backup."},
      {"Emplacement vidé.", "Slot emptied.", "Speicherplatz geleert.", "Ranura vaciada.", "Slot svuotato."},
      {"Sauvegarde exportée.", "Save exported.", "Spielstand exportiert.", "Partida exportada.", "Salvataggio esportato."},
      {"Sauvegarde importée. L'ancienne est dans les copies de sécurité.", "Save imported. The previous one is in the backups.", "Spielstand importiert. Der vorige liegt in den Sicherungen.", "Partida importada. La anterior está en las copias de seguridad.", "Salvataggio importato. Quello precedente è nei backup."},
      {" sauvegarde(s) Xbox 360 importée(s).", " Xbox 360 save(s) imported.", " Xbox-360-Spielstand/-stände importiert.", " partida(s) de Xbox 360 importada(s).", " salvataggio/i Xbox 360 importato/i."},
      {"Aucune sauvegarde de WWE 2K15 trouvée à cet endroit.", "No WWE 2K15 save found there.", "Dort wurde kein WWE-2K15-Spielstand gefunden.", "No se encontró ninguna partida de WWE 2K15.", "Nessun salvataggio di WWE 2K15 trovato."},
      {"Cette sauvegarde vient d'un autre jeu.", "This save belongs to another game.", "Dieser Spielstand gehört zu einem anderen Spiel.", "Esta partida es de otro juego.", "Questo salvataggio è di un altro gioco."},
      {"Ce fichier n'est pas une sauvegarde lisible.", "This file is not a readable save.", "Diese Datei ist kein lesbarer Spielstand.", "Este archivo no es una partida legible.", "Questo file non è un salvataggio leggibile."},
      {"Ferme le jeu avant de toucher aux sauvegardes.", "Close the game before touching the saves.", "Schließe das Spiel, bevor du Spielstände änderst.", "Cierra el juego antes de tocar las partidas.", "Chiudi il gioco prima di modificare i salvataggi."},
      {"Plusieurs sauvegardes trouvées : choisis un seul fichier.", "Several saves found: pick a single file.", "Mehrere Spielstände gefunden: wähle eine einzelne Datei.", "Se encontraron varias partidas: elige un solo archivo.", "Trovati più salvataggi: scegli un solo file."},
      {"Fichiers .zip", ".zip files", ".zip-Dateien", "Archivos .zip", "File .zip"},
      {"Tous les fichiers", "All files", "Alle Dateien", "Todos los archivos", "Tutti i file"},
  };
  const int column = opt.language == 4 ? 0 : opt.language == 3 ? 2 : opt.language == 5 ? 3 : opt.language == 6 ? 4 : 1;
  for (const auto& t : kTexts)
    if (std::strcmp(t[0], fr) == 0) return t[column];
  return fr;
}

// The Windows file dialog; empty when cancelled.
fs::path PickPath(bool save, bool folder, const wchar_t* default_name = nullptr) {
  IFileDialog* dialog = nullptr;
  if (FAILED(CoCreateInstance(save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                              IID_PPV_ARGS(&dialog))))
    return {};
  DWORD options = 0;
  dialog->GetOptions(&options);
  dialog->SetOptions(options | FOS_FORCEFILESYSTEM | (folder ? FOS_PICKFOLDERS : 0) | (save ? FOS_OVERWRITEPROMPT : 0));
  const std::wstring zip_name = Widen(st("Fichiers .zip")), all_name = Widen(st("Tous les fichiers"));
  if (default_name) {
    const COMDLG_FILTERSPEC filter[] = {{zip_name.c_str(), L"*.zip"}};
    dialog->SetFileTypes(1, filter);
    dialog->SetDefaultExtension(L"zip");
    if (save) dialog->SetFileName(default_name);
  } else if (!folder) {
    const COMDLG_FILTERSPEC filter[] = {{all_name.c_str(), L"*.*"}};
    dialog->SetFileTypes(1, filter);
  }
  fs::path out;
  if (SUCCEEDED(dialog->Show(nullptr))) {
    IShellItem* item = nullptr;
    if (SUCCEEDED(dialog->GetResult(&item))) {
      PWSTR path = nullptr;
      if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        out = path;
        CoTaskMemFree(path);
      }
      item->Release();
    }
  }
  dialog->Release();
  return out;
}

void DrawSaves(ImDrawList* d, ImVec2 o, ImVec2 area) {
  static std::vector<saves::Backup> backups;
  static saves::Slot slots[saves::kSlots];
  static uint64_t current_bytes = 0;
  static int current_files = 0;
  static double refreshed_at = -100;
  static int confirm = 0;  // pending destructive click: slot * 10 + action
  static double confirm_until = 0;
  const double now = ImGui::GetTime();
  if (now - refreshed_at > 3.0) {  // folder scans are not free; refresh every few seconds
    backups = saves::ListBackups(user_data);
    for (int i = 0; i < saves::kSlots; ++i) slots[i] = saves::ReadSlot(user_data, i + 1);
    current_bytes = 0;
    current_files = 0;
    for (const auto& p : saves::ProfileFolders(user_data)) current_bytes += saves::FolderSize(p, &current_files);
    refreshed_at = now;
  }
  if (now > confirm_until) confirm = 0;
  // Also a game started outside the launcher (shortcut, .bat): it writes the save too.
  auto running_now = [] {
    return (game_process && WaitForSingleObject(game_process, 0) == WAIT_TIMEOUT) || game::IsRunning();
  };
  // Refuses while the game runs (it writes the save); the page rescans after any action.
  auto allowed = [&] {
    refreshed_at = -100;
    const bool running = running_now();
    if (running) status = st("Ferme le jeu avant de toucher aux sauvegardes.");
    return !running;
  };
  // Second click within a few seconds for actions that overwrite or delete.
  auto confirmed = [&](int key) {
    if (confirm == key) { confirm = 0; return true; }
    confirm = key;
    confirm_until = now + 4.0;
    status = st("Clique encore pour confirmer.");
    return false;
  };
  auto failure = [&](const std::string& err) {
    if (err == "empty") return std::string(tr("Rien à sauvegarder pour l'instant."));
    if (err == "nosave") return std::string(st("Aucune sauvegarde de WWE 2K15 trouvée à cet endroit."));
    if (err == "several") return std::string(st("Plusieurs sauvegardes trouvées : choisis un seul fichier."));
    if (err == "format" || err == "read") return std::string(st("Ce fichier n'est pas une sauvegarde lisible."));
    return std::string(tr("Échec de la copie : ")) + err;
  };

  Panel(d, o, {o.x + area.x, o.y + area.y});
  SectionTitle(d, {o.x + 40, o.y + 26}, tr("SAUVEGARDES"),
               features::kSaveSlots ? st("Emplacements, export et import de tes parties") : tr("Copies de sécurité de tes parties"));

  // Left: the slots.
  const float x0 = o.x + 40;
  if (features::kSaveSlots) d->AddText(ui_font, 17, {x0, o.y + 102}, kWhite, st("EMPLACEMENTS"));
  for (int i = 0; features::kSaveSlots && i < saves::kSlots; ++i) {
    const int n = i + 1;
    const float y = o.y + 128 + 37.0f * i;
    const saves::Slot& s = slots[i];
    const std::string line = std::to_string(n) + ".  " + (s.used ? s.when + "  " + FormatSize(s.bytes) : std::string(st("vide")));
    d->AddText(ui_font, 16, {x0, y + 7}, s.used ? kWhite : kMuted, line.c_str());
    ImGui::PushID(100 + n);
    ImGui::SetCursorScreenPos({x0 + 236, y});
    if (Tile("put", confirm == n * 10 + 1 ? st("CONFIRMER ?") : st("SAUVER ICI"), {112, 31}, false, false, 14) && allowed() &&
        (!s.used || confirmed(n * 10 + 1))) {
      std::string err;
      status = saves::SaveToSlot(user_data, n, err) ? st("Partie enregistrée dans l'emplacement.") : failure(err);
    }
    ImGui::BeginDisabled(!s.used);
    ImGui::SetCursorScreenPos({x0 + 354, y});
    if (Tile("load", confirm == n * 10 + 2 ? st("CONFIRMER ?") : st("CHARGER"), {104, 31}, false, false, 14) && allowed() &&
        confirmed(n * 10 + 2)) {
      std::string err;
      status = saves::LoadSlot(user_data, n, err) ? st("Emplacement chargé. L'ancienne partie est dans les copies de sécurité.")
                                                  : failure(err);
    }
    ImGui::SetCursorScreenPos({x0 + 464, y});
    if (Tile("export", st("EXPORTER"), {112, 31}, false, false, 14)) {
      const std::wstring name = L"WWE2K15-save-slot" + std::to_wstring(n) + L".zip";
      const fs::path zip = PickPath(true, false, name.c_str());
      if (!zip.empty()) {
        std::string err;
        status = saves::ExportZip(saves::SlotFolder(user_data, n), zip, err) ? st("Sauvegarde exportée.") : failure(err);
      }
    }
    ImGui::SetCursorScreenPos({x0 + 582, y});
    if (Tile("del", confirm == n * 10 + 3 ? "?" : "X", {40, 31}, false, false, 14) && allowed() && confirmed(n * 10 + 3)) {
      saves::DeleteSlot(user_data, n);
      status = st("Emplacement vidé.");
    }
    ImGui::EndDisabled();
    ImGui::PopID();
  }

  // Right: current save, import, backups.
  const bool imports = features::kSaveSlots || features::kXbox360Import;
  const float x1 = features::kSaveSlots ? o.x + std::max(690.0f, area.x * 0.58f) : x0;
  const float w = o.x + area.x - 32 - x1;
  const std::string cur = current_files
      ? std::string(st("Sauvegarde actuelle")) + " : " + FormatSize(current_bytes)
      : std::string(tr("Aucune sauvegarde pour l'instant (elles apparaissent après la première partie)."));
  d->AddText(ui_font, 17, {x1, o.y + 102}, kWhite, cur.c_str(), nullptr, w);

  ImGui::SetCursorScreenPos({x1, o.y + 146});
  if (Tile("backup_now", tr("SAUVEGARDER MAINTENANT"), {w * 0.55f, 34}, false, true, 15)) {
    std::string err;
    if (allowed())
      status = saves::CreateBackup(user_data, err) ? std::string(tr("Copie de sécurité créée.")) : failure(err);
    refreshed_at = -100;
  }
  ImGui::SetCursorScreenPos({x1 + w * 0.55f + 8, o.y + 146});
  if (Tile("saves_open", tr("OUVRIR LE DOSSIER"), {w * 0.45f - 8, 34}, false, false, 14)) OpenFolder(user_data);

  if (imports) d->AddText(ui_font, 17, {x1, o.y + 194}, kWhite, st("IMPORTER UNE SAUVEGARDE"));
  const float bw = (w - 16) / 3;
  ImGui::SetCursorScreenPos({x1, o.y + 218});
  if (features::kSaveSlots && Tile("imp_zip", st("FICHIER .ZIP"), {bw, 34}, false, false, 14) && allowed()) {
    const fs::path zip = PickPath(false, false, L"");
    if (!zip.empty()) {
      std::string err;
      status = saves::ImportZip(user_data, zip, err) ? st("Sauvegarde importée. L'ancienne est dans les copies de sécurité.")
                                                     : failure(err);
    }
  }
  for (int folder = 0; features::kXbox360Import && folder < 2; ++folder) {
    ImGui::SetCursorScreenPos({x1 + (bw + 8) * (folder + 1), o.y + 218});
    if (!Tile(folder ? "imp_dir" : "imp_file", folder ? st("DOSSIER XBOX 360") : st("FICHIER XBOX 360"), {bw, 34}, false, false,
              13) || !allowed())
      continue;
    const fs::path picked = PickPath(false, folder != 0);
    if (picked.empty()) continue;
    bool wrong_game = false;
    const auto found = saves::FindXboxSaves(picked, &wrong_game);
    std::string err;
    if (found.empty())
      status = wrong_game ? st("Cette sauvegarde vient d'un autre jeu.") : st("Aucune sauvegarde de WWE 2K15 trouvée à cet endroit.");
    else if (saves::InstallXboxSaves(user_data, found, err))
      status = std::to_string(found.size()) + st(" sauvegarde(s) Xbox 360 importée(s).");
    else
      status = failure(err);
  }

  ImGui::SetCursorScreenPos({x1, o.y + 262});
  if (ImGui::Checkbox("##auto_backup", &opt.auto_backup)) SaveOptions();
  d->AddText(ui_font, 14, {x1 + 30, o.y + 262}, kWhite,
             tr("Copie automatique avant chaque lancement (garde les 10 dernières)"), nullptr, w - 30);

  d->AddText(ui_font, 17, {x1, o.y + 306}, kWhite, tr("COPIES DE SÉCURITÉ"));
  if (backups.empty()) d->AddText(ui_font, 15, {x1, o.y + 332}, kMuted, tr("Aucune copie pour l'instant."));
  float y = o.y + 330;
  for (size_t i = 0; i < backups.size() && i < 4; ++i) {
    const auto& b = backups[i];
    std::string when = b.name;  // yyyy-mm-dd_hh-mm-ss -> yyyy-mm-dd hh:mm:ss
    if (when.size() >= 19) { when.resize(19); when[10] = ' '; when[13] = ':'; when[16] = ':'; }
    d->AddText(ui_font, 15, {x1, y + 7}, kWhite, when.c_str());
    ImGui::SetCursorScreenPos({x1 + w - 130, y});
    ImGui::PushID(static_cast<int>(i));
    if (Tile("restore", tr("RESTAURER"), {130, 31}, false, false, 14) && allowed()) {
      std::string err;
      status = saves::RestoreBackup(user_data, b, err) ? std::string(tr("Sauvegarde restaurée."))
                                                        : std::string(tr("Échec de la restauration : ")) + err;
    }
    ImGui::PopID();
    y += 37;
  }
  if (!status.empty()) d->AddText(ui_font, 16, {x1, o.y + area.y - 58}, kGold, status.c_str(), nullptr, w);
}
