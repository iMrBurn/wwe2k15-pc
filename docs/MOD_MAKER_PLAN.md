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

## 1.0 target: parity with WWE '12's Mod Maker (user's decision, 2026-12-29)

Reference: `C:\Dev\wwe12-pc-ref` at 7537e14 (`docs/mod_maker.md` section 4 and on, `port/src/modmaker`, about 46,000
lines). States: **done** (tried in game), **untested** (coded, not tried in game), **missing**, **no** (not possible on
2K15, with the reason). Pages in the order they will be coded.

### 2K15 facts found for these pages (read from the game files, 2026-12-29)
- One superstar number everywhere (John Cena = 139): names in `string.pac` entry `500x`, child 0, text `1000 + number`;
  `movies\titantron\ent_NNNN_0_0.bk2` (320 x 320, Bink 2 `KB2i`; also `bel_`, `tag_`, `uni_`, `cre_`); crowd signs
  `audience.pac` `AUDE/BORD`, child id `number x 100 + k` (64 x 64 DXT, list `no01`); portraits `menu\menuHD2.pac`
  `SFAG` / `SFBG` / `SFCG` `/NNNN`, a 512 x 512 32-bit TGA (and the SD copy); grid icons `menuHD.pac` `MENU/SSFD`
  (64 x 64 DDS, child id = number); roster records `ch\chEtc.pac` `CHAR/DAT` (little-endian, number at +4, 12
  attributes at +0x25 to check), `CHAR/PRO` (moves).
- Main menu `menu\MnLayHD.pac` (`MLYE/...`), loading screens `menu\LoadHD.pac` `LOAD/...`, arena pictures
  `menu\MatchHD.pac` `MLYE/...`.

### Checklist

| # | WWE '12 page / feature | State | Notes for 2K15 |
|---|---|---|---|
| 0 | `.svrmod`, launcher install / on-off / remove, conflicts | untested | patch mods (changed entries); Launcher chat's MODS page |
| 0 | Whole-file changes in a mod (videos) | untested | `movies/*.bk2` only; written by the launcher like the archives |
| 0 | French / English | untested | |
| 1 | Home + first steps | untested | window compiled, not looked at |
| 2 | Game files: browse, preview, export, replace | untested | archive code checked offline; `.iso` reading missing |
| 3 | Media: portraits of the game's superstars | done | Superstar page; HD and SD; seen in game 2027-01-01 on John Cena (a very busy picture is simplified to fit) |
| 3 | Media: grid icon | done | not in WWE '12 (its SSFD was never done) |
| 3 | Media: entrance themes | missing | own songs work through the `music` folder; a per-superstar theme needs the Wwise `.pck` |
| 4 | Entrance videos | untested | a ready `.bk2` replaces one of the superstar's (Superstar page). MP4 / picture import: no Bink 2 encoder; **to try**: whether the game also plays Bink 1 (`BIKi`), for which WWE '12 has Kaiko's encoder |
| 4 | Add a new video to Create an Entrance | missing | needs game code, like WWE '12's |
| 5 | Crowd signs | untested | the game's own signs, one by one; adding signs: missing |
| 6 | Menu backgrounds (replace; random one per start) | untested | Game pictures page: main menu superstar (`MnLayHD` EM00), title, menus; random pick needs game code |
| 7 | Look: pictures by purpose, save as PNG | untested | Game pictures page: loading screens (`LoadHD`), arena selection, show logos; PNG export; all language and SD copies |
| 7 | Universe logos, match-up and arena pictures | untested | show logos (`UMTX`), match screens (`MatchHD` MB00-47), arenas (`MCAS`) |
| 8 | Belts & weapons | weapons untested, belts missing | Game pictures page: cages, ladders, chairs, weapons (`pac/bg/bgEtc.pac`); where the title belts are is still to find |
| 9 | Check mods (mod doctor) | untested | My mods page: on / off / remove, unreadable, missing file, does not fit, overlap, hand-put file, video size, not built |
| 10 | Help | untested | short; grows with each page |
| 11 | Superstars: attire textures, materials, 3D view | missing | `ch\chNNN.pac` (XCTD); model format to read |
| 11 | Threads parts, one more attire, entrance attire | missing | |
| 12 | CAW: list pictures, export / import | missing | 2K15 save layout and checksums to study |
| 13 | Arenas: retexture, ring colours | missing | `bg\bgNN.pac` (XCTD), must not grow |
| 13 | Arenas: 3D view, 3D editor, add objects | missing | |
| 13 | Arenas: new slots, VS screen, transition; ports | missing | needs game code and table study |
| 14 | New superstar (roster slot, FBX, attributes, portraits) | missing | needs a study of 2K15's DLC packages (`dlc\`) and game code |
| 15 | Moves & entrances: edit, play, preview, add, from other games | missing | motion formats to study; the largest block |
| 16 | My game discs (other games, their DLC) | untested | My game discs page: Xbox 360 and PS2 images or folders, kept in `modmaker_discs.txt`, open their files (read only); their DLC: missing |
| 16 | Animations viewer, installed mods in 3D | missing | |

Nothing is marked **no** yet. The one known block is encoding Bink 2 (row 4). Pages 11 to 16 are most of WWE '12's
46,000 lines and were built over weeks with many in-game checks: they are not a single batch.

### En français

La liste ci-dessus reprend chaque page du Mod Maker de WWE '12. Les premières (fichiers du jeu, portraits, vidéos,
pancartes, fonds, images, vérification, aide) se font assez vite. Les dernières (tenues en 3D, arènes, nouveaux
catcheurs, prises et entrées) sont de très loin les plus grosses et demanderont beaucoup d'essais dans le jeu. Aucune
n'est déclarée impossible ; seule la fabrication d'une vidéo à partir d'un MP4 est bloquée pour l'instant.

## Opening the other wrestling games (user's request, 2026-12-29)

Surveyed read only on this PC with `modmaker_check --survey` (up to about 200 `.pac` per game). "Textures" counts the
sample. Music and videos can be listed and copied out, not converted. Models and moves: nothing is read yet.

| Game (on this PC) | Opens | Textures | Music / video | Models / moves |
|---|---|---|---|---|
| SvR 2008 (360 iso) | yes, 259/259 | 4775/4837 | copy (`.bik`, `.fsb`) | no |
| SvR 2009 (360 iso) | yes, 248/248 | 4625/4664 | copy (`.bik`) | no |
| SvR 2010 (360 iso) | yes, 250/250 | 4959/4975 | copy (`.bik`) | no |
| SvR 2011 (360 files) | yes, 256/256 | 4770/4772 | copy (`.bik`) | no |
| WWE '12 (360) | yes, 262/262 | 5438/5440 | copy (`.bik`, `.pck`) | no |
| WWE '13 (360) | yes, 176/176 | 2663/2663 | copy (`.bik2`, `.pck`) | no |
| WWE 2K14 (360 iso) | yes, 180/180 | 3198/3198 | copy (`.bik2`, `.pck`) | no |
| WWE 2K15 (360) | yes, 194/196 (`dlc_mot01/03`: empty EPK8) | 3400/3400 | copy; replace videos with a `.bk2` | no |
| WWE 2K15 (PC) | yes, 158/158 | 918/918 | copy (`.bk2`, `.pck`) | no |
| WWE 2K16 (PC) | yes, 161/161 | 490/490 | copy (`.bk2`, `.pck`) | no |
| WWE 2K17 (PC) | yes, 162/162 | 412/412 | copy (`.bk2`, `.pck`) | no |
| WWE 2K18 (PC) | yes, 160/160 | 236/236 | copy (`.bk2`, `.pck`) | no |
| WWE 2K19 (PC) | yes, 161/161 | 10/10 (most entries not typed yet) | copy (`.bk2`, `.pck`) | no |
| WWE 2K20 (PC) | no: `.cak` containers | - | copy (`.bk2`, `.pck`) | no |
| WWE 2K22 (PC) | no archive; loose `.dds` listed to copy | not surveyed | copy (`.pck`) | no |
| WWE 2K23-2K26 (PC) | no: `.cak` containers | - | copy (`.pck`, `.bk2`) | no |

BC4/5/6H/7 textures of the PC games are decoded by the graphics card (`gpu_dds.h`). Xbox 360 versions of 2K16 and
2K17 exist but were not found on this PC: not verified. Missing for the next pass: the `.cak` containers
(2K20, 2K23+), typing 2K19's entries, sounds inside `.pck`, models and motions.

PS2 (user's request, 2026-12-29: "as on WWE '12"): discs are read (ISO 9660, `.iso` and raw `.bin`). PS2 superstars
page: the SmackDown discs' superstars by name (Just Bring It to SvR 2011), each attire's pictures to copy or save
(`ps2_disc.h`, vendored from WWE '12 PC 2.1.0, itself from Kaiko's tools, MIT). **Not tried on a wrestling disc**:
none on this PC (`modmaker_check --ps2 <disc>` checks one). Still to take from WWE '12: their entrance themes and
movies, arenas, and turning a PS2 superstar into a 2K15 one (needs the 2K15 model format, row 11).
