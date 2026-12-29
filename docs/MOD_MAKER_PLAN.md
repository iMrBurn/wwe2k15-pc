# Mod Maker for WWE 2K15 PC: plan

v1 written 2026-12-29, not compiled yet: see PORTING_PLAN of that date (the `.svrmod` is a patch, not whole files).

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
