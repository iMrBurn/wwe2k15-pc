# Mod Maker for WWE 2K15 PC: plan

v1 written 2026-12-29: compiles, archive code checked offline, window and game not tried yet (see PORTING_PLAN of that date (the `.svrmod` is a patch, not whole files).

## Base and credits
- Closest base: WWE '12 `port/src/modmaker` (same Win32 + ImGui stack, about 16,000 lines), itself started from Kaiko's
  SvR 2011 Mod Maker. Kaiko's own work: written OK "as credit is given", and MIT per Main (2026-12-27): check the
  LICENSE file in the repository before copying code. Third-party parts keep their own licences.
- Credit Kaiko in the README, release notes and the tool's About page. Never ship game data.

## Format
`.svrmod` (zip, `manifest.txt`), as SvR 2011 / WWE '12, with `game=wwe2k15`. Mods install to `mods\<Type>\<id>\`, can be
disabled, never modify the game files. Zip reader rejects `..`, drive letters and absolute paths.

## Steps (each tested in game before the next)
1. **Manager**: install / enable / disable / remove a `.svrmod`; the game mounts enabled mods on top of the loose
   `mods` folder (today's overlay, one winner per file; report conflicts). Launcher page belongs to the Launcher chat.
2. **Media mods**: songs (the `music` folder, once tested) and titantron `.bk2` replacement (works today). MP4 import
   only if the decode hook (PORTING_PLAN, 2026-12-27) works.
3. **Mod Maker window v1**: media page, read-only `.pac` browser, texture preview, save as `.svrmod`, problem checks.
4. **Textures**: menu images, crowd signs, logos inside `.pac` (2K15 uses XCTD-compressed entries: we can read them,
   re-compression is still to be written).
5. **Arenas** (replace one arena), then **attires / Superstar Looks**, **moves** last.

## To study before step 3
2K15 `.pac` variants (EPAC/PACH, BPE, XCTD, zlib text tables) for read AND write; what WWE '12's `svrfmt` already
covers; size limits when a replaced archive grows.

## Page-by-page comparison with the two references (2026-12-29)

References read: Kaiko's repository (2026-12-18: manual, page plan, `.svrmod` format, `app.cpp` page list) and WWE '12 PC
(`docs/mod_maker.md`, `port/src/modmaker`; the newest checkout is `C:\Dev\wwe12-pc-ref`, 2026-11-17, with more pages than
`C:\Dev\wwe12-pc`). Kaiko's published release was not looked at (no folder of that name on the Desktop).

"2K15" column: **now** = in our v1 (written, never compiled); **easy** = the files are known and v1's writer is enough;
**study** = a 2K15 format or game table is still unknown; **blocked** = no way known.

| Page / feature | Kaiko (SvR 2011) | WWE '12 | 2K15 | Order |
|---|---|---|---|---|
| Game files: browse, preview, export, replace | Game assets (+ models, motions, string tables, disc images) | Game files (+ `.iso`, text) | **now** (no `.iso`, no models / strings) | 1 |
| Install / enable / disable / remove mods | Installed mods + launcher tab | launcher `mods.h` | **easy**: port WWE '12's `mods.h` (Launcher chat). v1 only installs | 2 |
| Pictures by purpose: portraits, renders, loading screens, banners, logos | Icons & renders; Menus & renders | Look, Universe logos | **easy**: `game2dHD/SD.pac`, `menu\LoadHD.pac`, `menu\MatchHD.pac`; the tables that name each picture need reading | 3 |
| Menu backgrounds | Menu backgrounds (adds to the game's list) | Menu backgrounds (main menu / title superstar) | **study**: which entries of `menu\MnLayHD.pac`; replacing is easy, adding needs game code | 4 |
| Crowd signs | Crowd signs (global + per superstar) | Signs (per superstar) | **easy** to replace: `audience.pac` `AUDE/BORD` is there; per-superstar numbering to check | 4 |
| Title belts and weapons | Belts & weapons, Titles (name + art) | Belts & weapons (texture packs) | **study**: where 2K15 keeps them; names need the string tables | 5 |
| Superstar attire textures, 3D view | Superstar / Attires | Superstars | **study**: `ch\chNNN.pac` `EMD` entries are XCTD; needs v1's compressed write confirmed, then `Mask` formats and a model reader | 6 |
| Superstar Threads parts, CAW glasses, CAW pictures (save) | Threads parts, CAW glasses, CAW pictures | CAW (picture, export / import) | **study** (2K15 save layout); logos already done in game (`logo_import`) | 9 |
| Arenas: retexture, then replace | Arena + 3D editor, Backstage | Arenas (+ 3D view, ports, new slots) | retexture **study** (entry budget: in-place only); new slots and ports **study**, large | 7 |
| Mod doctor (what will go wrong) | every page + `mod_check.cpp` | Check mods | **easy** for v1's rules (entry size, format, conflicts); grows with each page | with each |
| Projects, simple step-by-step assistant, help page | `.svrproj`, Simple steps, Manual | wizard, Help | Help and size/format messages **easy**; projects later | with each |
| Entrance videos from MP4 | Titantron videos (writes Bink 1) | Videos | **blocked** for MP4 (2K15 is Bink 2, no encoder); a ready `.bk2` works today through `mods` | - |
| Entrance themes, sounds | Audio (theme, menu music, events) | Media (themes) | own songs: **now** through `music` (USER PLAYLIST); per superstar **study** (Wwise `.pck`) | 8 |
| Moves, taunts, entrances, move packs, animations, cutscenes | Moves & entrances, Animations, Cutscenes | Moves & entrances | **study**, very large | 10 |
| New superstars, match types | Superstar, Match types | New superstar | **study**, very large (roster tables and code) | 10 |
| From other games | My game discs, From another game | My game discs, ports | later; their converters are a base, 2K14 / 2K15 share much of the engine | 11 |

What to copy from their design: one page per thing the player wants to make (not per file format), everything
checked before saving with a plain sentence saying what to do, "Make the mod and install it" in one button, mods
under `mods\.svrmods\<Type>\<id>\` with a `disabled` file and a deployed-files list (WWE '12's `mods.h`, so two mods
can be merged and removed one by one; v1's direct write into `mods\pac` cannot). Ours differs on purpose in one
point: the `.svrmod` carries only the changed entries, never a whole game archive.

Next changes to v1, in this order: compile and test it; keep installed mods apart and rebuild `mods\pac` from the
enabled ones; a home page with the pictures-by-purpose pages; About / Help with the credits.

### En français

Ce qui existe chez les deux autres et qu'on peut reprendre : d'abord essayer la version 1 (voir et remplacer des
images dans les fichiers du jeu), puis la liste des mods (activer, désactiver, supprimer), les images du jeu rangées
par usage (portraits, écrans de chargement), les fonds de menu et pancartes, les ceintures, les tenues en 3D, les
arènes, les musiques ; en dernier les prises, les nouveaux catcheurs et l'import d'autres jeux. Pas possible pour
l'instant : fabriquer une vidéo d'entrée à partir d'un MP4.
