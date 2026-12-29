// One place to switch off features that are not tested yet (for a maintenance release cut from this tree).
#pragma once

namespace features {

// Launcher, SAVES page: 10 slots with .zip export / import.
inline constexpr bool kSaveSlots = true;
// Launcher, SAVES page: import of Xbox 360 save packages.
inline constexpr bool kXbox360Import = true;
// F10 menu: texture filtering and graphics card rows.
inline constexpr bool kMenuExtraGraphics = true;
// Launcher, SETTINGS page: "unrestricted match setups". The game cvar it turns on, "" = option hidden
// (no such cvar in the game yet).
inline constexpr const char* kUnrestrictedMatchesCvar = "";

// Launcher, MODS page: the list of .svrmod mods (install, on / off, remove).
inline constexpr bool kSvrModsPage = true;

}  // namespace features
