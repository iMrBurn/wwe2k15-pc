# WWE 2K15 runtime stability notes

## Scope

This file tracks the current ReXGlue build while it is brought up and stabilized, alongside the longer-term native-renderer work in [NATIVE_PORT_PLAN.md](NATIVE_PORT_PLAN.md). Keep addressing concrete crashes, missing compatibility behavior, and rendering defects in this build; do not label a noisy allocator probe a game-breaking failure without checking its call arguments and whether the game recovers.

## Milestones

1. **Identify the game build.** Record the region, title update, executable size, and SHA-256 of the user's `default.xex`. Keep the executable and all game data local and out of Git.
2. **Establish code generation.** Pin the ReXGlue SDK revision, generate code from the exact executable, and capture every unresolved call and configuration requirement.
3. **Build a minimal runtime.** Compile and launch without game-specific fixes. Save startup logs and classify each failure by subsystem.
4. **Reach stable gameplay.** Bring up menus, a single match, entrances, and arenas separately. Record graphics faults, missing assets, and timing issues by scene.
5. **Improve rendering and performance.** A/B one setting or patch at a time, with each experimental patch behind a disabled-by-default flag until verified.
6. **Package the project.** Document toolchain and setup steps; package code and required notices only, never game data.

## First diagnostic pass

Before changing engine behavior, capture:

- Exact Xbox 360 release, region, title update, executable size, and SHA-256.
- ReXGlue version/revision, enabled graphics backend, and the generated game configuration.
- Code-generation result, unresolved calls, warnings, and build result.
- Startup log, first visible screen reached, and any crash location or GPU/device-loss message.

If the game reaches rendering, record one repeatable scene and test one variable at a time. For black screens, distinguish device-loss/fence errors, loading waits, first-use shader compilation, and mid-scene render flashes before changing settings.

## Current baseline (2026-10-16)

- Input: `default.xex`, XEX2 format, 24,133,632 bytes; SHA-256 `1AAF88A63A57AD3435E5DB6B228809D06929A07BD8CB7296CFBA0D5A903E0503`.
- ReXGlue metadata: Title ID `545408B6`, Media ID `77BB6C49`, executable version `0.0.0.4`, file time `2014-09-22 14:50:27 UTC`.
- SDK: ReXGlue `0.10.0.2-dev.gc94f5eb`, built locally with Vulkan enabled. Tracy was disabled after an SDK link failure; no game code was changed for that.
- First codegen pass found four unresolved direct branches. After adding their targets and a broader scan of missing data-pointer, constructed-address, and merged functions, codegen completed with 568 function hints in the local config. One false candidate that split a function was removed after the SDK reported a branch crossing it.
- The first runtime launches exposed three additional unregistered calls (`0x83455738`, `0x82C1A970`, `0x82C155E0`) and one more target (`0x824700C8`) from the wider function sweep. These addresses are now registered.
- Codegen emitted three conditional branches as fatal despite their labels being present inside the same generated C++ function. `port/tools/patch_codegen.py` repairs only these cases to local `goto` statements and runs automatically between codegen and compilation. The latest Windows build completed successfully.
- The initial launcher omitted ReXGlue's Xenos GPU plugin and attempted to write shader cache under `Documents\wwe2k15`, which raised `filesystem_error: create_directories: Access is denied.` The target now stages and loads `rexgpu-xenos.dll`, and the launcher directs user data/cache to its local `user_data` folder.
- A hidden diagnostic run stayed alive for 45 seconds without a fatal error or shader-cache permission error; the log confirmed the Intel D3D12 adapter and shader storage initialized.
- A later runtime log showed that the game also uses the guest Xbox `cache:` partition (`EditEx.cac`, `CAR.cac`), separate from the host shader cache. `Wwe2k15App` mounts `cache:`, `cache0:`, and `cache1:` at `user_data/xbox_cache`; the subsequent log confirmed this mount.
- Direct executable startup now discovers game files from adjacent `assets`/`game` folders or `%USERPROFILE%\Desktop\WWE2K15`; ReXGlue supplies its normal platform user folder unless overridden. CMake copies the runtime TOML beside the executable so its settings load on double-click.
- The first direct-executable launch produced a black screen because log `wwe2k15_019.log` had no GPU adapter initialization: only the batch launcher had selected `xenos`. `Wwe2k15App::OnPreSetup` now selects the Xenos GPU plugin automatically when no plugin is specified. The rebuilt executable includes this change; verify the adapter initialization on the next run.
- The user subsequently confirmed reaching a 1v1 match, at approximately 3 FPS. The captured `wwe2k15_018.log` identifies Intel UHD Graphics (`0x8086:0xA788`), 6,252 invalid texture-fetch warnings, and 4,964 guest heap allocation failures before the user closed the game. The supported `gpu_allow_invalid_fetch_constants` option was briefly enabled, but is now disabled because ReXGlue warns that it may render invalid fetches incorrectly.
- The runtime config disables VSync to avoid frame-rate stepping. It now leaves the guest video mode at its default after the 640x480 experiment was followed by a crash on the RTX 5070 run. Invalid fetch constants remain rejected for rendering correctness.
- Log `wwe2k15_021.log` confirms Windows selected the NVIDIA GeForce RTX 5070 Laptop GPU. The run stops abruptly after repeated guest physical allocation failures; it contains no orderly shutdown or recorded fatal exception.
- At the time of the first capture, the failure log showed 3,330 `page count too big for requested range` allocations. ReXGlue already documented the matching 4 KiB ranged-allocation workaround for WWE '13. Applied the same title-specific offset handling to WWE 2K15 (Title ID `545408B6`); the patch is kept in `port/patches/rexglue-sdk-wwe2k15-memory-range.patch`. The follow-up below records the first run after rebuilding.
- The latest run (`wwe2k15_023.log`) confirmed a D3D12 crash: `DXGI_ERROR_DEVICE_HUNG` (`0x887A0006`) after about 65 seconds. The invalid-fetch bypass was enabled and produced no fetch warnings, but the GPU hung; reverted it. Added a `gpu_backend` runtime option to ReXApp and select Vulkan for WWE 2K15 to avoid the D3D12 path. The Xenos plugin supports both backends.
- Vulkan run `wwe2k15_024` closed normally after about 2.5 minutes, but warning logs rolled over repeatedly (more than ten 5 MiB files) due invalid texture fetches. Run `wwe2k15_025` with the bypass enabled also closed normally, with no invalid-fetch warnings, but still logged 3,333 `page count too big` allocation failures, 183 unimplemented XCTD compression queries, 12 missing `streaming_install.pck` requests, and three `Resolve region is empty` draw failures. The bypass therefore quieted the texture warnings without fixing the memory failures; because it can reinterpret invalid descriptors, the current build now disables it again while retaining Vulkan. The flicker and slow video need another run to determine whether the bypass affected the displayed artifacts.
- Log `wwe2k15_020.log` confirms the title initializes D3D12 on Intel UHD, then reports repeated physical heap allocation failures and unimplemented `XFileXctdCompressionInformation` queries. It also requests `GAME:\Sound\streaming_install.pck`, which is absent from the supplied game folder. These are separate compatibility/content issues; do not treat the missing streaming pack as confirmed required content.- The latest captured run, `wwe2k15_020.log`, initialized the Intel D3D12 adapter and closed normally, with no device-loss/fatal errors and no invalid-fetch warnings while the bypass was enabled. It still logged 3,330 physical-allocation range failures (`page count too big`), 3,878 parent-heap allocation failures, and 119 unimplemented XCTD-compression queries. These guest memory allocation failures are the strongest remaining evidence for the in-game instability and low frame rate.
- The completed pass reported seven functions larger than the SDK's 1 MiB code-size threshold: `0x82F2BFF0`, `0x82F39CD0`, `0x82F479B0`, `0x82F55328`, `0x82F624C8`, `0x82F6EE90`, and `0x82F7CB68`. Inspect these before treating generated output as ready to compile.
- `find_fptrs.py` suggested setjmp `0x833AF8F0` and longjmp `0x833AF5D0`. The generated PPC-to-C++ confirms the first saves the nonvolatile register context and the second restores it, so both addresses are enabled in `wwe2k15_config.toml`.

The SDK source confirms that the settings from the WWE 2K14 notes exist in this revision. Defaults are: `async_shader_compilation=true`, `gpu_allow_invalid_fetch_constants=false`, `readback_resolve="none"`, `render_target_path_vulkan=""`, `log_max_file_size_mb=5`, and `log_max_files=20`. These are SDK defaults, not measured game-run values.

## Follow-up after the memory and XCTD fixes (2026-10-16)

- An earlier experiment made `NtQueryInformationFile(XFileXctdCompressionInformation)` report “not compressed” for every host file and was later reverted: runs 031–032 hung at the first-menu load because the game then read genuinely compressed XCTD bytes as plain data. Keep the original `X_STATUS_INVALID_PARAMETER` result until VFS-side XCTD decompression exists. `port/patches/rexglue-sdk-xctd-compression-info.patch` is historical and must not be applied.
- The rebuilt game launched with Vulkan on the NVIDIA GeForce RTX 5070 Laptop GPU (run 026). It logged zero `page count too big for requested range`, invalid texture-fetch, or empty-resolve errors, compared with more than 3,300 range errors in run 025. It still logged 459 `failed to find contiguous range` messages during the short startup window. A trace shows the game repeatedly requesting decreasing large contiguous blocks, then continuing with smaller successful allocations; these messages may be its maximum-block probe rather than a fatal memory shortage. A full visible match has not yet been rechecked with this build.
- Runs 026–029 were short hidden diagnostics, not gameplay-performance measurements. Run 026 had one Vulkan “Skipping frame presentation due to async placeholder draw usage” warning. The logs cannot establish whether the flicker, video cadence, or 3 FPS issue is fixed.
- The game requests `GAME:\Sound\streaming_install.pck`, which is absent from the local dump. The supplied sound folder contains `Comm.pck`, `Game_Sound_E_S.pck`, and `Game_Sound_M.pck`; do not create a placeholder file. Confirm whether that request is optional or whether the dump is missing an installed content file before attempting to map it.
- The brief launch reconfirmed that the runtime initializes Vulkan on the RTX 5070. The available evidence does not yet establish stable entrances or match rendering at a target frame rate. Next, run a visible match on the rebuilt binary and capture a normal shutdown log; compare the flicker, video cadence, frame rate, and allocation behavior against run 025.
- Run 030 (the newest captured log) stayed alive for about 48 seconds with a clean shutdown, and logged only two `streaming_install.pck` open failures against twelve in run 025.

## First-menu load freeze and the XCTD answer A/B (2026-10-17)

- Visible tests on the rebuilt binary (runs 031-032, XCTD compression info returning "not compressed") stalled with an infinite first-menu load. The loader reached GPU pipeline creation, then froze after the audio streaming phase: no new kernel or filesystem activity while the process spun at 100 % CPU, and zero further pipeline creations after that point.
- Runs 024-025 (pre-fix) had churned the same loader stage for minutes: hundreds of pipeline creations interleaved with `XFileXctdCompressionInformation` failures. That activity never completed within the observed window back then either, so the freeze was introduced with the XCTD patch, not older behavior.
- Returning `not compressed` for genuinely XCTD-compressed files makes the guest read raw compressed bytes and spin silently in its own decompressor path. The answer cannot salvage real compressed data either way.
- Runs 033-034 verified the A/B conclusion: reverting the SDK patch to the original error behavior restored loader progress. Without trace logging (heavy logfile rotation slowed run 033 measurably), run 034 (base configuration, no trace) completed the first menu load with active rendering: 358 graphics pipeline creations and the usual invalid texture-fetch warnings while the invalid-fetch bypass stayed disabled.
- `port/patches/rexglue-sdk-xctd-compression-info.patch` is therefore NOT applied in the current SDK tree. Long-term fix candidates, in order: implement transparent XCTD decompression in the VFS for compressed streams (the only answer matching Xbox kernel behavior), or study the game-side branch that reacts to the query result before touching the answer semantics.

## First stable visible match (2026-10-17, run 034)

- With the XCTD patch reverted, the first menu completed loading and a 1v1 match ran at roughly 60 FPS on the RTX 5070 Vulkan build. This is the first measured stable gameplay milestone on the Windows prototype; the historical ~3 FPS symptom from the pre-memory-fix Intel D3D12 build no longer reproduces.
- In-game audio worked during the match, which supports treating the missing `streaming_install.pck` as non-critical content.
- Match flicker remains unresolved. Run 034 had no `Resolve region is empty` or async placeholder-draw skips, but logged 105,214 invalid texture-fetch warnings (bypass off), 4,281 `page count too big` failures, and 589 contiguous-range probes. Run 035 tested the invalid-fetch bypass: it silenced the warning flood without removing flicker. `readback_resolve="fast"` was separately tested in run 036 and crashed Vulkan; do not use it. Next investigation should trace invalid fetch descriptor handling and presentation/frame pacing rather than toggling these rejected settings again.
- Note: the runtime config changes stay local to `port/out/build/win-amd64-release/wwe2k15.toml` between tests; the tracked `wwe2k15_runtime.toml` keeps only measured, verified settings.

- Run 035 enabled gpu_allow_invalid_fetch_constants: it completed cleanly with no invalid-fetch warning flood and 423 pipeline creations; the earlier visual A/B showed the match flicker remained but no extra texture corruption. Run 040 on the RTX with bypass off produced 190,478 invalid-fetch warnings across 53.7 MB of rotated logs. The tracked runtime config now enables the bypass to reduce log/CPU overhead while the actual invalid-fetch decoding is investigated.

- Run 044/045: ported the existing NVIDIA fuzzy alpha-test epsilon to the Vulkan SPIR-V shader path and enabled it with `use_fuzzy_alpha_epsilon=true`; this is a targeted flicker fix, but no in-match visual verdict was captured in these shell-launched runs. Run 045 selected the RTX 5070 and produced zero invalid-fetch warnings with the bypass enabled.
- Run 045 also confirmed the old Documents pipeline-cache path could not be opened for writing. `Wwe2k15App::OnConfigurePaths` now points `cache_root` beside the executable, and Vulkan successfully created `cache/shaders/shareable/545408B6.fbo.vk.xpso`; verify warm-start shader reuse and match pacing in a visible session.

## Vulkan presentation pacing instrumentation (2026-10-18)

- Log 062 showed the Vulkan backend skipped at least one frame because it used an asynchronous placeholder pipeline. It did not record how often this happened, so that warning alone could not explain the reported slow video or match flicker.
- The local Xenos/Vulkan plugin now emits a low-rate sample every five seconds of active swap traffic: swap requests and frames skipped while shader pipelines are pending. The change is tracked in `port/patches/rexglue-sdk-vulkan-pacing-stats.patch` and shipped in the current local `rexgpu-xenos.dll`.
- Use the next visible match/video session to compare swap-request cadence with async-skip counts. This telemetry can rule shader compilation in or out; it does not itself fix or prove an FPS improvement.
## streaming_install.pck investigation (2026-10-16)

- The game opens `GAME:\Sound\streaming_install.pck` shortly after GPU bring-up (about 1.3 s after Vulkan adapter init in run 030), receives `X_STATUS_NO_SUCH_FILE` (0xC000000F), and keeps running with degraded streamed audio; every captured run shut down cleanly afterwards.
- The failure is a read request, not a write attempt. `GAME:` is mounted through `Runtime::SetupVfs` as a `HostPathDevice` whose read-only flag follows the `allow_game_relative_writes` cvar (default disabled). On that device, an open-for-write fails with `X_STATUS_ACCESS_DENIED` (0xC0000022) or falls through `CreateEntry`, while a `FILE_OPEN`/`kOverwrite` open of a missing file returns exactly `X_STATUS_NO_SUCH_FILE` from `VirtualFileSystem::OpenFile`. The observed status therefore matches a plain read open.
- The series precedent supports real content, not a generated cache: the PC releases of WWE 2K22 through 2K26 ship `sound/streaming_install.pck` as an authored 265-563 MB Wwise streaming bank.
- Conclusion: the pack is expected authored content, the dump does not include it, and its absence degrades streamed audio without crashing. Do not create a placeholder file. If the file is ever available from the user's own copy of the game, mount it beside the dump rather than putting a hand-made file in the game folder.

The working manifest contains a machine-local path to the user's XEX and is ignored by Git. Start from `port/wwe2k15_manifest.example.toml` and point it at your own game files on another machine. The generated C++ is large and remains ignored.

## Full match log review (2026-10-18, run 061)

- The RTX 5070 Laptop GPU / Vulkan session reached normal window close and `Execution complete`; the log contains no fatal renderer or process termination error. This confirms a complete match session, but the log does not record frame-time or FPS measurements.
- Startup emitted 4,281 `page count too big` allocator-probe messages and 4,858 parent-heap wrapper messages in a short burst around 20:12:56.46. These probes are expected failed candidates; changing their log level does not alter allocation results and should reduce log overhead, but the burst lasted only milliseconds and is not evidence for the reported in-match stutter.
- 577 contiguous-range search failures, 189 XCTD compression-info queries, and 12 missing `streaming_install.pck` requests were also logged. Preserve the XCTD error return (the “not compressed” experiment caused the first-menu hang). The latest streaming pack requests did not prevent normal session shutdown.
- The run created several graphics pipelines during transitions. Persistent shader cache already exists locally, but the log alone cannot tell whether remaining stutter comes from shader compilation, video decode, or frame pacing. Do not claim a smoothness fix until frame-time capture and a visual A/B confirm it.
- Runtime diagnostic cleanup: `port/patches/rexglue-sdk-log-noise.patch` demotes only repetitive expected allocator-probe/wrapper messages and repeated unsupported XCTD query messages to debug. It does not change allocation or file-query results.

## Pre-match video capture review (2026-10-18, run 066)

- The user capture is 6.5 seconds, H.264 at 30 FPS (1918x1072); 185 of 195 captured frames have distinct full-frame hashes. The capture shows match selection transitioning through the Night of Champions visual into the loading screen. It does not show a sustained 5-FPS renderer stall during those 6.5 seconds.
- The matching Vulkan log reports about 56 swaps/s at 20:55:41, then about 30 swaps/s from 20:55:46 through 20:56:11, with 0 shader-pending skips in those intervals. It climbs back toward 60 swaps/s by 20:56:21. The game closes normally at 20:56:25.
- The capture itself overlaps the ~60-swap/s interval. Sampled `.bk2` assets report a nominal 29.97 FPS stream, so the later ~30-swap/s interval may be the title's intended movie/loading cadence rather than a decode slowdown. The sampled files expose no video decoder to FFmpeg, so their metadata does not reveal decoded-frame timing.
- This ties the observed slow section to the video/loading transition, not shader compilation or a Vulkan device failure. Swap requests do not measure Bink frame decode or guest frame time, so they cannot prove whether the movie is decoded slowly, the guest is deliberately pacing at 30 Hz, or the title's loading work is starving rendering.
- Next diagnostic: correlate guest CPU/frame time and Bink2 (`.bk2`) frame updates with Vulkan swaps across the same transition. Avoid changing Vulkan shader settings based on this capture; the measured intervals had no pending-shader skips.

## Local launcher

- `Lancer WWE 2K15.bat` opens the native Win32/D3D11 Dear ImGui launcher. It validates and remembers the selected `default.xex` folder, starts the Xenos plugin with Vulkan and SDL input, and provides controls, mods, saves, about, and log-folder pages. Game data stays outside the repository; user data goes under `%LOCALAPPDATA%\WWE2K15`.
- CMake builds and stages `WWE 2K15 Launcher.exe` and the batch entrypoint beside `wwe2k15.exe`. Set `WWE2K15_IMGUI_DIR` to the SDK's `thirdparty/imgui` when using an installed SDK package.

## Porting rules

- Do not assume WWE '12 or WWE 2K14 addresses, function names, loader hooks, compression paths, or ReXGlue settings apply to WWE 2K15.
- Keep all game-specific patches behind explicit flags until their correctness and payoff are measured.
- Preserve logs and exact configuration for each comparison run.
- Verify native replacements against the original behavior before enabling them by default.
- Never commit the game executable, disc image, extracted game assets, save data, or copyrighted audio/video.

## Open items

- Exact WWE 2K15 Xbox 360 executable/build and title update.
- ReXGlue SDK revision and whether this project needs SDK changes.
- Visible rendering, menu entry, and a repeatable first match.
- Repeatable test scene and baseline performance.

## Hot-thread profile during intro videos (2026-10-20)

- One guest thread sits at about 97 % CPU while Vulkan still reports about 60 swaps/s and 0 shader-pending skips. All 12 `cdb` stack samples of that thread (`port/tools/sample-hot-thread.ps1`) land in `sub_82BA4738`, called by `sub_82BA8208` from `sub_82BA5FA8` (the function that calls `VdSwap`), which is the title's render thread.
- `sub_82BA8208` is the D3D command-ring wait loop: it spins on `sub_82BA4738` (a `db16cyc` delay loop plus a tick-timeout check) until the ring read pointer written back by the GPU command processor passes a target. High CPU on this thread is therefore a spin-wait, not decode work, and does not by itself show a CPU bottleneck. The wait is for the command processor / GPU side.
- During the same run the process' GPU 3D engine was only at about 26-61 %, so the GPU was not saturated in the intro. The command-processor thread was at about 20 % CPU.
- The machine was running on battery (`Win32_Battery.BatteryStatus = 1`). Earlier WWE '12 work showed this laptop throttles or drops the RTX 5070 on battery, so slow-video tests must be done plugged in.
- Not yet measured: the slow scenes themselves (menu videos, nameplates). Next step is to run the same sampler there and watch the ring read-pointer writeback cadence in the Xenos plugin.
- Symbolizing: relink the existing objects with `/debug /map /opt:ref /opt:icf` into a scratch folder (the `.text` size matches the shipped exe), then `llvm-symbolizer --relative-address --obj=<relinked exe>` on the `wwe2k15+0x...` offsets from `cdb`. The relinked exe is only for symbols and is not run.

## Video decode thread and AVX2 (2026-10-20)

- In a slow menu video the render thread was still spin-waiting on the command ring, but a second guest thread ran at about 83 % CPU inside the title's video decoder (`sub_8353xxxx`, reached from `sub_8352EE10`). Its leaf frames were `rex::ppc::simde_mm_srav_epi16` / `sllv_epi16`, which widen to 32-bit and use variable 32-bit shifts; the build targeted `x86-64-v2`, so SIMDe emulated those with scalar loops.
- The helpers are about 3x faster at `x86-64-v3` in a microbenchmark (0.56 s vs 0.19 s). The presets now use `x86-64-v3`, so the build requires an AVX2 CPU (Haswell / Zen 1 or newer).
- Same scene on the v3 build: the decoder thread dropped to about 14 % CPU and mostly sleeps in `KeDelayExecutionThread`, but swaps in the slow video only rose from about 20/s to about 26/s. A second limiter remains on the render/command-processor side (GPU 3D engine only about 5 % busy, the render thread spinning in `sub_82BA8208`). Next: sample the command-processor thread and the Xenos plugin during the video.
- Building without re-running codegen: configure a fresh build dir, then replace the `codegen` and `patch_codegen.py` custom commands in its `build.ninja` with a no-op so the existing `port/generated` sources are reused.

## Timer resolution and the command-processor sleeps (2026-10-20)

- In the slow menu video the Vulkan command-processor thread (`t17220`) was asleep in `Sleep` in all six `cdb` samples while the render thread spun in `sub_82BA8208`, waiting for the ring read pointer. SDK `CommandProcessor` waits with `Sleep(wait / 0x100 ms)` in `WAIT_REG_MEM` when the `vsync` cvar is true, and the GPU VSync worker also loops on `Sleep(1 ms)`.
- The SDK never raises the Windows timer resolution (no `timeBeginPeriod`), so each 1 ms sleep lasts about one 15.6 ms tick. `Wwe2k15App::OnPreSetup` now calls `timeBeginPeriod(1)`. Effect in game not yet measured.
- The cvar is named `vsync` (not `gpu_vsync`). `gpu_vsync = false` in `wwe2k15_runtime.toml` therefore does nothing; do not rely on it. Setting `vsync = false` would also change the vblank interval to 1 ms and may make the game run too fast, so test it separately.


## Title Update 4 and DLC (2026-10-20, branch `tu4`)

- The user's TU package `tu00000004_00000000` is STFS `LIVE`, title `545408B6`, media `77BB6C49` (same as the dump), version 4. It holds `default.xexp` plus `plist360.*` and `pac/...` overrides. The eight DLC packages are `LIVE` marketplace content for `545408B6`.
- ReXGlue already applies a sibling `default.xexp` in `UserModule::LoadFromFile`, for both codegen and runtime: the image goes from executable version `0.0.0.4` to `0.0.6.4`. As in the WWE '13 recomp, the code is therefore generated from the TU-patched image, and this build needs TU4 beside `default.xex`.
- Function hints were remapped from the base image to TU4 by matching masked instruction sequences in dumps of both loaded images: 541/568 matched. Three of the four base tail-call targets matched exactly the three unresolved branches reported by the first TU4 codegen. Ambiguous 16-byte stubs and unmatched addresses stay commented in `wwe2k15_config.toml`. A scan of TU4 data words for code pointers that follow a function end added the rest, including `0x82362BF8` (a runtime FATAL); kernel import thunks (`0x8353xxxx`) were excluded.
- Hook addresses moved: render ring wait `sub_82BA8208` -> `sub_82BB0180`, poll `sub_82BA4738` -> `sub_82BAC6B0` (only a data offset differs), setjmp/longjmp `0x833AF8F0`/`0x833AF5D0` -> `0x833B90F0`/`0x833B8DD0`.
- `Wwe2k15App` mounts `UPDATE:` on `<game>\update` (TU data files) and installs each STFS package in `<game>\dlc` once with the SDK's `ContentManager::InstallContent` (extracted under user data `0000000000000000\545408B6\00000002`). The automatic game-folder search now only accepts a folder that also holds `default.xexp`.
- `port/patches/rexglue-sdk-xam-content-root-name.patch` fixes a dangling `string_view` in deferred `XamContentCreate`: opening the DLC crashed with `Dispatch thread: deferred completion threw 'Invalid UTF-8'`. The WWE '13 recomp carries an equivalent fix.
- Loading a match hit `0x82350878`, one of 211 16-byte virtual-call thunks (`lwz r12,0(r3); lwz r11,x(r12); mtctr; bctr`). They are reached indirectly and not referenced from data, so the pointer scan missed them; the base config had all 211 registered. The 8 missing TU4 thunks (the ambiguous stubs above among them) are now registered.
- Verified on TU4 + DLC with keyboard input: DLC notice ("THE ASCENSION tag team is available"), main menu, the character select with DOWNLOADED SUPERSTARS enabled (greyed without DLC), and a complete match load (John Cena vs Roman Reigns, Night of Champions) at ~60 swaps/s with no FATAL.
- First TU4 + DLC run on the RTX 5070 Ti: TU applied, `UPDATE:` mounted, 8 DLC installed and enumerated, title demo at ~60 swaps/s, no FATAL in 100 s. Menus, DLC roster content and a match are not yet verified on TU4.

## Victory-scene corruption and the invalid-fetch bypass (2026-10-20, TU4)

- With `gpu_allow_invalid_fetch_constants = true`, the user saw large visual bugs in victory scenes. Captures showed a WrestleMania XXX sign (the title-screen demo arena) drawn in the Royal Rumble arena, a black patch on Roman Reigns' arm, and red-tinted crowds. Accepting "invalid"-type texture fetch constants samples whatever texture was last at that address.
- With the bypass off, two Cena vs Reigns matches (Royal Rumble and Elimination Chamber arenas) ran to the victory scene and the Exit/Rematch menu with none of those defects, no FATAL, and ~60 swaps/s in play (30 during the usual cutscene/transition intervals).
- The bypass had been enabled only to stop a log flood (~16,000 warnings and 40+ MB of rotated logs per match). `port/patches/rexglue-sdk-texture-fetch-log-once.patch` now logs each distinct rejected constant once (cap 256), so a full match logs ~26 such lines. The tracked runtime config sets `gpu_allow_invalid_fetch_constants = false`.
- `port/patches/rexglue-sdk-empty-resolve.patch` treats an empty resolve region as a successful zero-sized copy (as the console and the WWE '13 recomp do) instead of failing the draw: 48 `Resolve region is empty` / `PM4_DRAW_INDX_2 Failed in backend` pairs per match went to 0.
- Not yet tested: `execute_unclipped_draw_vs_on_cpu = true` (Xenia default, enabled by the WWE '13 recomp for an EDRAM wrap). Try it next if match flicker remains.

## Black screens during entrances (2026-10-20, TU4)

- A rejected "invalid"-type fetch constant first appeared just before an entrance black-out: `81404800 10A69086 000B209F ...`, a 160x90 8888 texture (1/8 of 1280x720), i.e. a post-processing render target. The SDK now accepts invalid-type constants whose base page holds GPU-written (resolve) data, cvar `gpu_allow_invalid_fetch_of_gpu_written` (default on), while still rejecting the rest (stale asset memory caused the victory-scene corruption). Rejected constants per match dropped from 26 to 2, and the victory scene stayed clean.
- That did not remove the black-outs. Captures every 5 s show ~20 s of black between Cena's and Reigns' entrances, plus ~10 s inside Reigns' entrance, at 30 swaps/s and with no GPU error. The black-out starts exactly when the title opens `GAME:\Sound\streaming_install.pck` and `dlcN:\sound\streaming_install.pck` (all absent). The leading hypothesis is that entrance loading waits on that missing streamed content; not confirmed. Compare with a console capture or a dump that contains the pack.

## Entrance black-outs fixed with the FSI render-target path (2026-10-22)

- Frame counters added to the Vulkan presentation sample showed 4,000-11,000 draws and ~80 resolves per frame during the black entrance frames: the game renders the scene, the output is lost. Removing the titantron videos did not change it (not Bink), and `readback_resolve=full` did not either.
- `render_target_path_vulkan = "fsi"` (EDRAM emulated with fragment shader interlock) removed the black-outs: Reigns' entrance, The Shield titantron and the walk to the ring render correctly, with 0-2 black frames per run left at load transitions, ~30 swaps/s in entrances and ~60 in the match (RTX 5070 Ti). The host render-target path is the likely culprit (EDRAM aliasing between formats); FSI is now set in the tracked runtime config.
- A full Cena vs Reigns match under FSI (RAW arena) ran 10 min to the victory scene and the Exit/Rematch menu: 1 black capture out of 120 (a load transition), no FATAL, clean victory scene. Still unchecked: GPUs without fragment shader interlock (AMD), which fall back to the host-RT path.

## Mode sweep under FSI (2026-10-22, TU4 + DLC, RTX 5070 Ti, keyboard)

All ran with no FATAL and reached their end screens:
- One on One, I Quit (Cena vs Reigns, SummerSlam): entrances with titantron, match, victory, Exit/Rematch. 2 black captures of 100 (load transitions).
- 2K Showcase: archive Bink videos (1280x720, smooth), CM Punk Money in the Bank entrance and match load.
- Creations > Superstar: 3D editor, head/hair parts and their thumbnails (render-to-texture) correct.
- Universe: RAW card, Divas match (AJ Lee vs Nikki Bella, AI vs AI) to victory and Next Match; tag rivalry match (R-Truth & Xavier Woods vs Ryback & Curtis Axel) to victory and Next Match.
- Swap rate alternates between 60 and 30 per second in matches (30 dominates in the tag match). The original Xbox 360 game targets 30 FPS in matches, so 30 is not necessarily a regression; an uncapped 60 FPS mode would need a game-side patch.
- Not tested: Who Got NXT, Hell in a Cell / ladder / Royal Rumble, MyCareer, saves of created content.

## Optimisation CPU (2026-10-26)

- Patchs SDK repris du port WWE '12 : `rexglue-sdk-timer-sleep.patch` (fil TimerQueue qui tournait à vide),
  `rexglue-sdk-cores-warning.patch` (avertissement « Too few processor cores » une seule fois sur les PC < 6 fils),
  `rexglue-sdk-thread-name.patch` (course sur le nom d'un thread).
- `wwe2k15_render_wait_yield` activé par défaut (jeu et launcher, clé `gpu_wait_yield`). Mesure A/B, 1v1 Cena vs
  Reigns, 720p : entrées 30 fps dans les deux cas, 170 % → 84 % d'un cœur ; match 60 fps dans les deux cas,
  200 % → 115 %, écart max 20,4 → 18,6 ms. Le fil de rendu (XThread F8000058) passe de ~92 % à ~1 %.
- Reste : « GPU Commands » ~53 % d'un cœur en match (fil du SDK) ; chargements (le budget du chargeur de WWE '12,
  sub_82819258, n'a pas d'équivalent évident dans 2K15 : à chercher en échantillonnant un chargement).
- Processeurs : le jeu et le SDK sont compilés en `x86-64-v2` (SSE4.2, processeurs de 2009 et après) au lieu de
  `x86-64-v3` (AVX2), qui aurait planté au lancement sur les vieux processeurs et certains Pentium/Celeron. Aucune
  instruction AVX écrite à la main dans le SDK ni le code généré. Mesuré en match : 113 % d'un cœur (v2) contre
  115 % (v3), 60 fps. Le SDK produit maintenant ses PDB (`/Z7`, `/DEBUG /OPT:REF /OPT:ICF`, même code).
- « GPU Commands » échantillonné en match (PDB + llvm-symbolizer) : 35 % d'attente, puis WriteRegister (~15 %),
  UpdateBindings (7 %), IssueDraw. `rexglue-sdk-gpu-register-writes.patch` : les paquets type 0 consécutifs
  passent par WriteRegisterRangeFromRing (copie groupée des constantes de shaders) et la recherche du registre
  inconnu n'est faite que si le journal gpu est en debug. GPU Commands 52 % → 41 %, jeu 112 % → 100 %, 60 fps.
- Textes : `src/text_hook.cpp` crochète l'inflate du jeu (sub_82B529A0) et remplace « console Xbox 360 » par
  « PC » dans les 5 langues (23 textes au démarrage, vérifié à l'écran en français). Xbox Live / Store inchangés.

## Superstar Threads / readback des resolves (2026-10-26)

- Symptôme (rapport Discord) : tenues et peau en bandes de couleurs brouillées dans Panoplie Superstars et
  en match. Même cause que WWE '12 (commit b24b370 de ce projet) : le jeu compose la tenue sur le GPU, fait un
  resolve, puis le CPU relit la texture pour la compresser en DXT ; sans readback il compressait une mémoire vide.
- `readback_resolve` du SDK était à "none". "some"/"fast" perdaient le device Vulkan dans le match de démo :
  `EvictOldReadbackBuffers` détruisait des tampons encore écrits par une soumission en vol (et tous au-delà de
  256 clés). "full" seul : 37-56 fps en match.
- `rexglue-sdk-readback-resolve.patch` : suivi `submission_written` + éviction seulement des tampons terminés ;
  cvar `readback_resolve_formats` (2,6,15 = k_8, k_8_8_8_8, k_4_4_4_4 ; les 25/26 = 16_16/16_16_16_16 sont la
  scène) ; pas de readback pour une cible redessinée 60 images de suite (`readback_resolve_repeat_limit`, ~38 par
  image en match) ni pour une cible 16:9 de 1024 px et plus (jugée par sa forme : le niveau 0 d'une tenue fait
  1024x1024 = 4 Mo ; l'exclure par la taille laissait les gros plans brouillés, vu par l'utilisateur).
  Mesuré (même arène RAW) : match 60 fps, entrées 30 fps ; tenue « ROSE » correcte dans Panoplie.
- Options de codegen (skip_lr, *_as_local) : avec les huit, blocage au démarrage avant la 1re image (aucune
  ligne « Guest pacing »). Désactivées dans `wwe2k15_config.toml`, à réactiver une par une. Exe 112 → 81 Mo.

## Image disque (.iso) (2026-10-26)

- Demandé par 2-3 joueurs. `rexglue-sdk-disc-image.patch` (repris du port WWE '12) : `game_data_root` peut
  être un fichier `.iso` (XDVDFS), monté par le `DiscImageDevice` du SDK au lieu d'un `HostPathDevice`.
- Le code est généré depuis l'image TU4 : avec une ISO, `default.xexp`, `update\` et `dlc\` sont dans
  `game_update\` à côté de l'exe ; `OnLoadXexImage` superpose ce dossier au disque (overlay VFS) pour que
  le chargeur trouve `game:\default.xexp`. Le launcher a « CHOISIR UNE ISO… », détecte une `.iso` dans `game\`
  et installe la TU / les DLC dans `game_update\`.
- Testé : ISO fabriquée avec `port/tools/dev/make_xiso.py` (sans TU ni DLC, 7,6 Go), TU ajoutée par le
  launcher, jeu lancé depuis le launcher jusqu'aux écrans de chargement à 60 fps. Pas encore testé avec une
  ISO de joueur (XGD2/XGD3 à l'offset de partition, gérés par le SDK).

## (Rendu) Host render-target path ("rtv") on NVIDIA and AMD: entrance black-outs not reproduced (2026-10-26)

- The PC has two Vulkan devices: RTX 5070 Ti (device 0) and an AMD Radeon iGPU (0x1002:0x164E, device 1; select with `--vulkan_device=1`). The AMD iGPU does expose `VK_EXT_fragment_shader_interlock`, so with the default config it also runs the FSI path. Any `render_target_path_vulkan` value other than `fsi` selects the host render-target path (the SDK has no "rtv" value; `fbo` is only a documentation name). The SDK does not log which path it took.
- Test: `ab3.sh`-style run (title -> 1v1 Cena vs Reigns, RAW) with a capture every ~3 s through the entrances, TU4 + DLC, current build.
  - NVIDIA, `--render_target_path_vulkan=rtv`: entrances (Cena, Reigns, The Shield titantron) render correctly; 4 black captures of 30, isolated, load transitions.
  - AMD iGPU, default (FSI): entrances correct (3-4 fps, the iGPU is slow).
  - AMD iGPU, `--render_target_path_vulkan=rtv` (real host-RT path on AMD): entrances correct, one black stretch of ~4 captures between Cena's and Reigns' entrances = the load transition (same spot as the 2026-10-20 note), Reigns' entrance then renders.
- So the "everything black, thousands of draws lost" entrance bug of 2026-10-20/22 is not reproduced with the host path any more, on either vendor. Likely fixed since by other changes (invalid-fetch of GPU-written data, empty resolve, readback resolve), or it depends on a GPU/driver we do not have. No SDK change made.
- Next if an AMD tester still reports it: ask for the log and GPU model; a log line naming the selected render-target path would help (not added).

## 540p : étude sur le code, sans le PC (2026-10-26, Perf)

- Le jeu n'a pas de constantes 1280x720 faciles à compter : 105 `li ...,1280`, 58 `li ...,720`, 76 `li ...,640`
  dans le code généré, mais seulement 8 fonctions ont les deux (`sub_8228E420`, `82908AF8`, `82A363B0`,
  `82A368E0`, `82AB1390`, `832E5668`, `833B8DD0/90F0` dont les deux dernières sont setjmp/longjmp, faux positifs).
  Aucun comptage fiable de « sites de création de cibles » par recherche de constantes.
- La bibliothèque D3D de la console (`sub_82BBAD00`, `82BBB280`, `82BC02D8`, `82BBE760`) appelle
  `VdQueryVideoMode` / `XGetVideoMode` / `VdSetDisplayMode` : le jeu lit le mode vidéo de la console
  (largeur, hauteur, widescreen, hi-def). Les jeux 360 adaptent d'ordinaire leur taille de rendu à ce mode
  (480p, 720p, 1080i), donc le jeu sait peut-être déjà rendre en 848x480 ou autre.
- Le SDK expose ce mode par deux cvars : `video_mode_width` (1280) et `video_mode_height` (720) (SDK
  `src/kernel/xboxkrnl/xboxkrnl_video.cpp`, `src/ui/window.cpp`). Le plugin Xenos ne fait que multiplier par
  `resolution_scale`; il ne choisit pas la taille des cibles, c'est le jeu qui le fait.
- Hypothèse à tester (aucun code à écrire) : lancer avec `--video_mode_width=960 --video_mode_height=540`
  (puis 848x480 = vrai mode SD 16:9 de la console). Commande prête :
  `bash port/tools/dev/ab3.sh res540 <dossier exe> --video_mode_width=960 --video_mode_height=540`
  et lire dans le journal la ligne « Frame activity ... frontbuffer ... WxH » ainsi que les captures
  (menus, entrées, ombres, interface). Si la taille du frontbuffer change, le jeu suit le mode : faisable
  par simple réglage + option du launcher. Si elle reste 1280x720, il faudra chercher les tailles de cibles
  dans `sub_82BBAD00` et la création de surfaces D3D (`RB_SURFACE_INFO`, pitch), ce qui est risqué
  (post-traitement, ombres et interface sont probablement calibrés en 1280x720).
- Estimation : faisable si le jeu suit le mode vidéo (test d'une minute), risqué sinon, pas raisonnable si
  il faut patcher plusieurs dizaines de sites. Rappel : le goulot de 2K15 est le processeur, le 540p ne
  sert qu'aux cartes graphiques intégrées.
- Résultat du test (fait par (Main), écran titre, ~1 min) : avec `--video_mode_width=960 --video_mode_height=540`, le
  journal garde « frontbuffer 115D6000 1280x720 » (3 mesures sur 3) et l'image est identique. 2K15 ignore le mode
  vidéo, au moins aux menus : le 540p par simple réglage ne marche pas. La suite (patcher les tailles de cibles)
  demanderait beaucoup de sites : pas de chantier sans l'accord de l'utilisateur.

## (Rendu) "BaseHeap::Alloc failed to find contiguous range" is a probe, not a shortage (2026-10-26)

- Every launch logged ~460-600 `[error] [sys] BaseHeap::Alloc failed to find contiguous range` (459 in one burst on the main guest thread right after the pipeline storage load, ~62 more ~40 s later on another thread).
- One launch to the title screen with `[log.levels] krnl = "trace"` and `--log_noisy=true`: all 459 come from `MmAllocatePhysicalMemoryEx` (physical heap, 64 KB pages, min=0 max=0xffffffff, align 0x10000). The game asks for 0x1e000000 (480 MB), then drops 1 MB per refusal until a size fits (0x2a00000 = 42 MB), then frees that block at once (`MmFreePhysicalMemory`): it measures the largest free physical block. The 0 return is handled by the game. No `NtAllocateVirtualMemory` failed. The second burst was not traced (after the measurement window), probably the same probe.
- Fix: `rexglue-sdk-log-noise.patch` now logs this miss at debug (as it already did for the sibling messages); new `rexglue-sdk-alloc-fail-warning.patch` logs one warning, the first time `NtAllocateVirtualMemory` really fails, so a real shortage on a tester's PC is still visible. SDK rebuilt and installed, game relinked; not run after the change (check the next log: the error lines should be gone).

## Petit processeur simulé (2026-10-26, Perf)

- Affinité posée par `(Get-Process wwe2k15).ProcessorAffinity` après le lancement (`start /affinity` n'a eu aucun
  effet : masque resté FFFF). Scripts : `port/tools/dev/smallcpu.sh <tag> <masque> <exe dir>` (démo),
  `AFF=<masque> bash ab3.sh|loadsample.sh ...`.
- PC de test (RTX 5070 Ti, cœurs rapides). Démo de l'écran titre : 8+ cœurs 60 fps ; 4 cœurs 60 fps (écart max
  19-33 ms) ; 2 cœurs 48-59 fps, un écart de 354 ms.
- Match complet (ab3), 4 cœurs : entrée 30 fps, match 60 fps, écarts 18-33 ms, comme sans limite. 2 cœurs : entrée
  30 fps avec pointes de 235 ms, début de match 50-59 fps avec écarts de 33-35 ms, une pointe de 394 ms à la
  transition.
- CPU par fil en match : « GPU Commands » 45 % (4 cœurs) / 52 % (2 cœurs) d'un cœur, le plus lourd de loin ; puis
  trois fils du jeu à 12-16 % chacun, audio ~3 %. Total ~100-120 % d'un cœur. Sur un vrai petit processeur
  (cœurs 2x plus lents), « GPU Commands » approcherait 100 % d'un cœur : il serait le goulot, car il est
  séquentiel. Piste principale : alléger ce fil (SDK `command_processor`, UpdateBindings, IssueDraw).

## (Rendu) FSI vs host render-target path: GPU cost, cold shader cache (2026-10-26, RTX 5070 Ti)

Demo match from the title screen (`port/tools/dev/gpu_matrix.sh`, `gpu_compare.sh`; `nvidia-smi` every 0.5 s over 30 s). Warm cache = the dev PC's. Host = any `render_target_path_vulkan` other than `fsi`.

| run | GPU load avg (max) | GPU power | CPU | fps / worst gap |
|---|---|---|---|---|
| host 720p | 30 % (35) | 60 W | 101 % | 60 / 18.7 ms |
| FSI 720p | 48 % (60) | 71 W | 95 % | 60 / 18.9 ms (one 35.8 ms) |
| host 1440p | 46 % (51) | 91 W | 111 % | 60 / 18.8 ms |
| FSI 1440p | 73 % (77) | 106 W | 106 % | 57-60 / 19.3 ms (two ~34 ms) |

- The host path costs about 35-40 % less GPU time than FSI at both resolutions (30 vs 48 %, 46 vs 73 %); CPU is the same.
- Cold shader cache (exe copy with an empty `cache\`): FSI held 60 fps, 229 pipelines built during the run; host path dipped to 55-58 fps with ~34 ms gaps and built 418 pipelines (the host path needs about twice as many pipeline variants). `skipped for pending shaders` stayed 0 in every run; the demo only covers an easy scene, so this is a lower bound.
- Host path visual check (NVIDIA): entrances (see section above), match in RAW, and Superstar Threads attire (Adam Rose, clean, not scrambled) are correct. Victory scene and shadows were not compared side by side.
- Caches are per path (`545408B6.fsi.vk.xpso` / `.fbo.vk.xpso`): switching path restarts from a cold cache for that path.

## « GPU Commands » allégé : jeux de textures et constantes (2026-10-26, Perf)

- `rexglue-sdk-descriptor-reuse.patch` : (1) `UpdateBindings` réécrivait à chaque dessin les jeux de descripteurs
  textures/échantillonneurs (TODO d'origine « Reuse texture and sampler bindings if not changed ») ; il compare
  maintenant les vues/échantillonneurs au dernier jeu écrit de l'image et ne réécrit que s'ils changent (oublié à
  l'ouverture de chaque image). (2) La copie des constantes flottantes des shaders se fait par séries de
  constantes consécutives (un memcpy par série) au lieu d'un par constante ; sortie identique octet pour octet.
- Échantillon (match, 2 cœurs) : après le correctif 1, les lignes chaudes de `UpdateBindings` étaient la copie des
  constantes du vertex shader (ce qui a mené au correctif 2) ; viennent ensuite `ExecutePacket`,
  `UpdateSystemConstantValues`, `IssueDraw`, `log::gpu`.
- Mesures, 2 cœurs, match 1v1 : « GPU Commands » 52,4 % → 47 % d'un cœur, total 126 % → 119 %. Sans limite :
  GPU Commands 38,9 %, total 96 % (avant ~41 % / ~100 %), 60 fps match / 30 fps entrées, aucune perte de
  périphérique. L'image est identique à l'œil (arène RAW : textures, foule, ring corrects). Gain réel mais
  modeste (~10 % du fil) : bruit de mesure ±3 points.
- Reste à voir : `rex::log::gpu` apparaît dans les échantillons (journal à gpu = info ?), `ExecutePacket`,
  `UpdateSystemConstantValues`.
- `rexglue-sdk-gpu-register-writes2-level-cache.patch` (s'applique après `gpu-register-writes`) : le niveau de
  journal gpu est lu une fois (statique) au lieu d'un appel inter-DLL à chaque écriture de registre. Mesure à 2
  cœurs : 46,4 % contre 47 % pour « GPU Commands » : dans le bruit, gain d'environ 1-2 %. Après les deux
  correctifs précédents le profil de « GPU Commands » est plat (aucune ligne ne dépasse ~2 % des échantillons) ;
  d'autres gains demanderaient de réduire le nombre de dessins ou de paralléliser, pas de micro-optimiser.

## (Rendu) Issue #3: matches at 2-10 fps on an RX 6750 XT -> "auto" render-target path (2026-10-27)

- Reporter's logs (0.1.3-beta, 2560x1440, FSI): menus 60 fps; in the match 10,500-10,800 draws and ~70 resolves per frame at 2.5-4 fps, "GPU-ring wait 0%". The same per-frame work runs at 60 fps on the RTX 5070 Ti, so the GPU side is ~20x slower, not the CPU.
- Our own AMD Radeon iGPU (`--vulkan_device=1`) logs from 2026-10-26, same match, 720p: FSI 3-6 fps, host render targets 14-18 fps. AMD drivers serialize overlapping fragments for the interlock, so FSI is 3-4x slower than the host path there; on NVIDIA FSI costs ~1.6x GPU time (section above). The host path's entrances were checked on that iGPU on 2026-10-26 (correct, only load-transition blacks).
- `rexglue-sdk-render-path-log.patch` now also adds `render_target_path_vulkan = "auto"`: FSI, except on AMD (vendor 0x1002), which gets host render targets; "fsi" still forces FSI, any other value forces the host path. The startup log line names the choice ("auto, AMD GPU" / "auto, non-AMD GPU"). `wwe2k15_runtime.toml` uses "auto", and the launcher's "Rendu précis (FSI)" box now passes "auto" when ticked (still "rtv" when unticked). Checked: RTX 5070 Ti -> FSI, Radeon iGPU -> host.
- Not done yet: GPU time per frame (timestamp queries) in the 5 s log, so every report says GPU-bound vs CPU-bound. It touches `vulkan/command_processor.cpp`, which (Perf) is changing for the pipeline cache; to do after that lands.

## Issue #4 : Ryzen 5 PRO 4650G, Vega 7, pilote AMD 22.20 (2026-10-27, Perf)

- Journaux du testeur (`work_issue_logs\i4`) : 720p, chemin hôte (pas de FSI sur Vega). Menus 60 fps ; match
  30-37 fps avec 2 000-6 000 dessins par image et ~9 000 copies (resolves) par 5 s ; au chargement du match des
  écarts de 1,1 s, 1,5 s et 4,7 s (11,7 fps sur 5 s) pendant que 60-130 pipelines graphiques sont créés par
  seconde. 359 puis 498 créations de pipelines par lancement.
- Le SDK n'avait **aucun VkPipelineCache** : le pilote recompilait chaque pipeline à chaque lancement (le fichier
  .xpso ne garde que les descriptions). `rexglue-sdk-pipeline-cache.patch` ajoute un cache pilote persistant
  (`<cache>\shaders\<vendeur>-<appareil>-<pilote>.vk.pcache`, ~10 Mo, rechargé au lancement, sauvé au plus toutes
  les 30 s et à l'arrêt) et journalise le temps total passé dans `vkCreateGraphicsPipelines`.
- Mesure sur ce PC (iGPU AMD `--vulkan_device=1`, chemin hôte forcé `--render_target_path_vulkan=rtv`) : le pilote
  récent crée un pipeline en ~0,4 ms (439 pipelines = 162-204 ms), donc ici le cache ne change rien (écart max au
  chargement 296 ms → 131 ms, dans le bruit). Le gain n'est donc PAS prouvé ; il dépend du pilote 22.20 du
  testeur, dont la compilation semble 100 fois plus lente. À faire confirmer par le testeur (ligne « Saved the Vulkan
  driver pipeline cache ... ms in total » à la fin de la partie, puis 2e lancement).
- iGPU de ce PC (Raphael, 2 CU, bien plus faible qu'un Vega 7) : match à 15-20 fps avec le processeur à 38 % d'un
  cœur (« GPU Commands » 16 %) : c'est le GPU qui limite, pas le processeur. Anisotropie 0 au lieu de 4x : +2 à
  3 fps (~+12 %). Le goulot probable sur Vega 7 est le même : GPU/bande passante (résolutions + 2 000-6 000 dessins).
- Pistes : (1) anisotropie 0 par défaut pour les iGPU (préréglage « faible » du launcher) ; (2) mesurer le coût
  GPU par passe (timestamps GPU, prévu par (Rendu)) avant de toucher aux resolves ; (3) 540p impossible (voir
  plus haut).
- (later the same day) GPU time per frame is now logged: `rexglue-sdk-vulkan-gpu-time.patch` writes a timestamp at the start and end of every Vulkan submission and logs every 5 s `GPU time: busy N% of 5.0 s, X ms per presented frame (frames, submissions)` (cvar `vulkan_log_gpu_time`, default on; a warning if the device has no graphics-queue timestamps). Read it next to "Guest pacing": a frame rate below 60 with GPU busy near 100 % is GPU-bound, with GPU busy low it is CPU- or sync-bound. Title screen, 720p: RTX 5070 Ti 5-13 % (0.8-2.2 ms/frame), Radeon iGPU 54 % (9 ms/frame).
- Confirmation avec les timestamps GPU de (Rendu) (`GPU time: busy ...`), iGPU AMD de ce PC, chemin hôte, match :
  GPU occupé 81-91 % du temps, 54-63 ms de GPU par image présentée (~15 fps). Le jeu est donc bien limité par le GPU
  sur iGPU ; il reste à savoir quelles passes coûtent (resolves, post-traitement, dessins).

## (Rendu) D3D12 backend test (2026-10-27)

- The installed SDK already contains the D3D12 backend (`REXGLUE_USE_D3D12=ON` in the SDK cache, D3D12 objects in `rexgpu-xenos.dll`); `--gpu_backend=d3d12` does select it (log: `DXGI adapter: ...`). No separate build was needed. `--d3d12_adapter=1` picks the AMD iGPU.
- Runs of ~2 min from the title to the attract-mode demo match, one instance at a time:
  - RTX 5070 Ti, D3D12, current config (`readback_resolve = "full"`): `DEVICE_HUNG` (TDR) about 70 s after launch, when the demo match loads. Same as the October 2026 note on Intel.
  - AMD iGPU, D3D12: same TDR, with or without `readback_resolve`.
  - RTX, D3D12, `render_target_path_d3d12=rov`: multi-second stalls, then the same TDR.
  - RTX, D3D12, `--readback_resolve=none`: no TDR, 60 fps, but `nvidia-smi` showed ~1 % GPU load at 1440p (Vulkan, same scene: 68 %, 12 ms GPU time per frame). D3D12 was very likely not drawing the 3D scene, so this is no performance result.
  - Reference on the AMD iGPU, Vulkan (auto = host path), demo match 720p: 42-43 fps, GPU busy 98 %, 23 ms per frame (GPU-bound).
- Vulkan-only parts of our port with no D3D12 equivalent: `readback-resolve` (format filter, repeat limit, shape skip; D3D12 only has the plain `d3d12_readback_resolve` switch, so Superstar Threads would need it ported), `render-path-log` / "auto" (D3D12 has its own default: host RTV, ROV on Intel), `vulkan-gpu-time`, `vulkan-pacing-stats` and the local frame counters, `pipeline-cache`, `descriptor-reuse`, the mailbox present option, and the launcher's vertical sync / "rendu précis" options. Shared code that does apply to both: fuzzy alpha (DXBC has it), `resolution_scale`, `empty-resolve`, texture fetch checks, register-write work.
- Conclusion: D3D12 does not help weak or old-driver GPUs today: it hangs on both vendors in the first 3D scene, and the one configuration that survives does not render it. Making it usable means debugging the TDR in the Xenos D3D12 backend, then porting the readback and our Vulkan fixes: work on a renderer we would replace anyway if the native renderer goes ahead (see `NATIVE_PORT_PLAN.md`, feasibility section of 2026-10-27). Not recommended.

## Coût GPU par passe sur l'iGPU AMD (2026-10-27, Perf)

- `rexglue-sdk-vulkan-gpu-time2-passes.patch` (après `vulkan-gpu-time`) : option `vulkan_gpu_pass_profile=true` (désactivée
  par défaut, ralentit le GPU) ; un timestamp est écrit à chaque changement de type de travail enregistré (scène,
  profondeur seule, rectangles = passes plein écran, resolves) et la ligne « GPU passes per presented frame » est
  journalisée toutes les 5 s. Les timestamps vident le pipeline : les temps sont gonflés, seules les proportions comptent.
- Mesure : iGPU AMD de ce PC, chemin hôte (`--vulkan_device=1 --render_target_path_vulkan=rtv`), match 1v1, ~15 fps :
  par image présentée, scène 28 ms (~1 900-2 700 dessins), rectangles 8,3 ms (23 passes plein écran, ~0,36 ms
  chacune : post-traitement), resolves 7,0 ms (60-78 copies de cibles, ~0,1 ms chacune), profondeur seule ~0,1 ms
  (2 112 dessins sans écriture couleur, quasi gratuits). Total ~44 ms contre ~54 ms sans le profil.
- Lecture : ~65 % scène, ~19 % post-traitement, ~16 % resolves. Rien n'est « gaspillé » de façon évidente :
  supprimer des resolves ou des passes plein écran changerait l'image. Leviers sans changer l'image : anisotropie 0
  (+~12 % d'images, déjà dans le préréglage Performance du launcher, avec chemin hôte et sans AA) ; le reste demande de
  réduire le nombre de dessins de scène côté jeu (foule, ring), ce qui n'est pas faisable proprement.
- Piège corrigé : `MarkGpuPass` doit ouvrir la soumission avant d'enregistrer (le tampon de commandes différé est
  remis à zéro à l'ouverture, ce qui effaçait la première marque).

## 2026-10-27 (Perf) — Native renderer: CPU hot paths read from source (no game run)

Read on request of (Main) while the PC was taken by (Rendu): `port/src/reblue/gpu/{hooks/draw,draw,constant_buffers,
pipeline/pipeline_cache}.cpp`, `port/src/native/svr_geometry.cpp`. Nothing was run or built; every point below is a
candidate to measure, not a measured gain.

- **Per draw**, on the render thread, under the single `state().mutex`: `SvrBindDrawGeometry` (one `std::map` lookup
  per used stream and for the index buffer, plus a hash of each buffer's guest bytes once per frame: dynamic
  buffers in full, big static ones by 32 x 64-byte samples), `FlushRenderStateLocked` (pipeline-state hash
  `XXH3` of the whole `PipelineState`, then an `unordered_map` lookup only when a dirty bit is set), then the
  constants.
- **Constants are the most expensive item on a small CPU.** In the native build `vertexShaderConstants` and
  `pixelShaderConstants` are forced dirty at every draw (inline XDK setters are not hooked), so each draw copies and
  byte-swaps two 4 KiB blocks into write-combined memory, plus rebuilds the shared block (32 texture slots, sampler
  `memcmp`s). `ReuseBlock` (skip the copy when the guest bytes are identical to the previous draw's) exists and is on
  for Android, where it was 44 % of the render thread; on PC it was a `constexpr false` ("until measured").
  **Change made (default unchanged):** it is now the cvar `svr_reuse_constant_blocks` (false on PC, true on Android)
  so it can be A/B-tested without a rebuild; the `[perf] cpu per frame` line already prints "constant blocks N
  uploaded, M reused". Cost of the check is a 4 KiB `memcmp` per stage per draw; expected to win when consecutive
  draws share a material, to be measured on 2-4 cores before turning it on.
- **Pipelines are built synchronously on the render thread** the first time a state is seen
  (`GetOrCreatePipeline` -> plume `vkCreateGraphicsPipelines`), and plume passes `VK_NULL_HANDLE` as the pipeline
  cache (`plume_vulkan.cpp:1674`): nothing persists between runs, so every launch re-pays all driver compiles as
  hitches, worst on weak CPUs/iGPUs. A persistent `VkPipelineCache` (same idea as `rexglue-sdk-pipeline-cache.patch` for
  the Xenos path) would fix that. It needs a change in plume, which lives outside the repo
  (`C:\Dev\native-deps\plume`, pinned by `setup.ps1`), so it needs a patch file or a decision from (Main) on how plume
  patches are stored. Not done.
- Smaller: the shader-cache lookups are one `unordered_map` find under a mutex at shader creation only (not per
  draw), and shader conversion uses all cores but two (cvar `wwe2k15_shader_threads`): on a 2-core CPU that is zero
  workers, check `ResolveThreads` behaviour on a 2-core affinity before the first-launch test (the log line "Native
  shaders: preparing ... N / 609 done" will show it).
- `wwe2k15_native` threads: `thread_cpu.ps1` already accepts both process names.

### Measurement plan (scripts written, not yet run)
- `port/tools/dev/native_vs_xenos.sh <tag> <xenos|native> <exe dir> <mask|-> [args]`: one demo-match run with
  optional core affinity, prints time to title, fps / worst gap, per-thread CPU and the `[perf]` lines.
- `port/tools/dev/native_matrix.sh [exe dir]`: Xenos vs native x all / 4 / 2 cores x NVIDIA / AMD iGPU, plus a native
  4-core run with `svr_reuse_constant_blocks=true`. About 45 min of the PC; the native demo trigger (render work >= 6 ms
  in a `[perf]` line) is unvalidated: check the first log. Warm both shader caches first.
- Loading time: the same script prints the seconds to the first "Guest pacing" line (title screen); a load-to-match
  comparison still needs `loadsample.sh` adapted to the native exe.

### Native vs Xenos on small CPUs and the AMD iGPU (measured 2026-10-27, Perf)
Demo match, 30 s of per-thread CPU, `port/tools/dev/native_matrix.sh` (+ rerun of 4 rows). NVIDIA = RTX 5070 Ti,
iGPU = AMD Radeon on `--vulkan_device=1` / `--svr_gpu_device`. Cores simulated by process affinity (all = 16 threads,
F = 4, 3 = 2). "gap" = worst frame gap in the last 6 pacing lines. CPU is % of one core, whole process.

| GPU | cores | Xenos (host RT) | Native |
|---|---|---|---|
| NVIDIA | all | 60 fps, gap 18-19 ms, CPU 91 % | 60 fps, gap 20-23 ms, CPU 71 % |
| NVIDIA | 4 | 60 fps, gap 19-34 ms, CPU 107 % | 60 fps, gap 22-24 ms, CPU 97 % |
| NVIDIA | 2 | 58-59 fps, gap 34-36 ms, CPU 113 % | 60 fps, gap 19-22 ms, CPU 102 % |
| iGPU | all | 21-35 fps, gap 83 ms, CPU 37 % | 60 fps, gap 26-31 ms, CPU 74 % |
| iGPU | 4 | 30-39 fps, gap 66-84 ms, CPU 49 % | 60 fps, gap 29-33 ms, CPU 99 % |
| iGPU | 2 | 29-38 fps (last 2 samples were menus), CPU 33 % | 60 fps, gap 28-32 ms, CPU 108 % |

- Native holds 60 fps everywhere, including 2 cores (about one core busy), where Xenos drops to 58 on the dGPU
  (its `GPU Commands` thread alone takes 49 % of a core) and to ~30 on the iGPU. On the iGPU the native exe is
  CPU-bound, not GPU-bound, at 2-4 cores (render thread 30-38 % of a core).
- `svr_reuse_constant_blocks=true` (NVIDIA, 4 cores): 94 % vs 97 % CPU, same 60 fps: within noise, left off on PC.
- Native is not lighter in total CPU on 2-4 cores (97-108 % vs 107-113 % Xenos on the dGPU); it is the fps and the
  frame pacing that are better.
- Time to the demo match from launch: native 55-94 s, Xenos dGPU 78 s (the demo starts after the title idle time, so
  this is not a loading measure). Title screen at 4-6 s of log time for both.
- Caveats: the first native demo trigger (render work >= 6 ms) fired on the title screen; replaced by "geometry hashed
  per frame >= 1 MB" (title 0, match 2+ MB). The Xenos iGPU rows use a 130 s fallback because `draws/frame` never
  reached 3000 there. The Vulkan driver pipeline cache (`plume-pipeline-cache.patch`) wrote `cache\<uuid>.vk.pcache`
  files (3-4 MB per GPU) but plume's messages go to stderr, so no load/stall gain was measured: not yet verified.

## 2026-10-27 (Perf) — Keyboard text entry: first findings (work paused, the user came back to the PC)
- 2K15 imports `XamShowKeyboardUI` and calls it from one place: the XDK wrapper `sub_83389A78` (TU4 address), itself
  called twice from `sub_833715C8`, a big system-dialog dispatcher (3200-byte frame, switch of 52 cases), called from
  one site in `wwe2k15_recomp.126.cpp`. Which screens reach it is not known yet.
- Test run (Xenos exe, `[log.levels] krnl = "debug"` so the SDK's `XamShowKeyboardUI(...)` line shows): CREATIONS >
  SUPERSTAR > NEW > template > OTHER tab (LB = key `1`, RB = key `3`) > ACCEPT asks "No changes ... Entrance Attire,
  finish editing?" (YES/NO, default NO; the left stick key `A` held 130 ms did not move the choice, try a longer hold
  or `--keybind_dpad_left`). The name screen was not reached before the test stopped, and no keyboard line was logged
  up to there. WWE '12's generated code is not on this PC, so its grid functions cannot be matched by instruction
  similarity; they have to be found in 2K15 itself (PAGE_GUARD trap on a text widget, as in WWE '12's notes).
- `port/tools/dev/nav.ps1` now also knows the keys `1`, `3`, `I`, `K`, `J`.

### Keyboard text entry: test plan (drafted offline, 2026-10-27, Perf)
Skeleton: `port/src/text_entry_kbd.cpp` (not in CMake yet; `Wwe2k15KbdInit(window())` to be called from
`Wwe2k15App::OnPreLaunchModule`; hooks are TODO). Reference: WWE '12 PC `port/src/native/wwe12_kbd.cpp` (module) and
`wwe12_kbdscan.cpp` (dev probe: F6 = scan guest memory for the typed marker text, F5 = PAGE_GUARD radar that logs the
RIP of every write on the buffers' pages).

1. **Slot** (about 30 min, nothing else running, user not on the PC). Close other games; `tasklist`.
2. **Launch** the Xenos exe with the pad-like keybinds so dialogs can be answered:
   `wwe2k15.exe --game_data_root=C:/Dev/games/WWE2K15-TU4 --mnk_mode=true --keybind_dpad_up=Up --keybind_dpad_down=Down
   --keybind_dpad_left=Left --keybind_dpad_right=Right` and in the exe-side `wwe2k15.toml` add
   `[log.levels]` / `krnl = "debug"` (restore the file afterwards: the build copies it back anyway). The stick key `A`
   held 130 ms did not move the YES/NO choice of the "finish editing?" dialog: use `LEFT`/`RIGHT` (D-pad) there.
3. **Key sequence** (`nav.ps1 -keys`, each line then a `-shot`): title `ENTER:500,WAIT8` (twice more `SPACE:300,WAIT10`
   for the two ATTENTION screens) > main menu `S:150` x4 to CREATIONS > `SPACE:300,WAIT2` (submenu) > `SPACE:300,WAIT8`
   (SUPERSTAR > NEW) > `SPACE:300,WAIT8` (template list) > `SPACE:300,WAIT15` (editor, HEAD tab) > `1:150` (LB, wraps
   to the OTHER tab) > `S:130` x7 (ACCEPT) > `SPACE:300,WAIT3` (dialog, default NO) > `LEFT:200` (YES) > `SPACE:300,WAIT10`.
   Expected: the name entry. If the game goes back to the editor, check the shot taken at 1-2 s (a "name"/"info"
   screen may flash) and try `EDIT ENTRANCE ATTIRE` first, or Create a Title (CREATIONS > CHAMPIONSHIP > NEW), or
   Create a Story text, which are the screens the user wants.
4. **Decide case A or B** from the log: any `XamShowKeyboardUI(` line (SDK, krnl debug) while the name screen shows =
   case A (the SDK's ImGui dialog; check that the physical keyboard types in it, `SetTextInputActive`). No line and an
   on-screen letter grid = case B.
5. **Case B, find the functions** (same method as WWE '12): (a) on the grid, type a known marker with the pad (e.g.
   "ABC"); (b) scan guest memory for the marker as ASCII and UTF-16 (port `wwe12_kbdscan.cpp` F6 into a dev-only
   `wwe2k15_kbdscan.cpp` guarded by an env var at configure time; the guest base is `REX_KERNEL_MEMORY()`); (c) set
   PAGE_GUARD on the pages holding the hits and log the RIP of each write while typing one more letter (F5); (d)
   symbolize the RIPs: `llvm-symbolizer --obj wwe2k15.exe` at 0x140000000 + offset with `wwe2k15.pdb` (build dir) ->
   function names `sub_8xxxxxxx` (TU4 addresses); the writer called from the "insert" path is the memset/memcpy pair,
   its caller is the insert function; (e) the widget draw function is the one that reads the line text every frame:
   hook candidates by instruction similarity against WWE '12's `sub_824C9228` are not possible (no WWE '12 generated
   code here), so take the function that draws a text widget and reads the same string, found with a read trap on the
   line page (PAGE_GUARD also fires on reads) and its caller chain with `stackscan.ps1`.
6. **Probes to log** (`wwe2k15_kbd_log`): editor address, insert text and caller LR, BACK caller, screen/widget names
   (widget name offset +0x60 in WWE '12; check in 2K15), the grid's line count limits.
7. **Implement** the TODOs in the skeleton, add `src/text_entry_kbd.cpp` to both executables in `CMakeLists.txt`, call
   `Wwe2k15KbdInit`, build, test in a name field and in Create a Story; keep `wwe2k15_kbd = true` default only if
   case A/B works; with a pad connected nothing changes (keys only go to the text while a text screen is seen).

## (Mods) Create a Story leftovers in 2K15 TU4? (2026-10-27)

Read-only look at `C:\Dev\games\WWE2K15-TU4`; nothing copied into the repo, no game launched.

**Found (readable, uncompressed data only):**
- `pac\menu\menu.pac` (EPAC, 38 MB, not compressed) holds a table of statistics counters. One of them is
  `BASIC_CREATE_STORY_COUNT`, next to `BASIC_CREATE_SUPERSTAR_CAS_COUNT`, `..._DIVA_CAS_COUNT`, `..._ENTRANCE_COUNT`,
  `..._FINISHER_COUNT`, `..._ARENA_COUNT`, `..._CHAMPIONSHIP_COUNT`. That is a usage counter name inherited from 2K14,
  not a feature. `pac\_startup.pac` contains the word `STORY` twice (context not read, file is EPAC).
- No file, folder or `plist360.def` entry (list of every pac) has "story", "scenario", "storyline", "rival" or "feud"
  in its name. The only create-related pacs are `createmode.pac` (55 KB), `menu\CAE.pac` (create an entrance, 3.3 MB),
  `menu\sas.pac` (11 KB), `edit\ed*.pac`, `edit\casThumb*.pac` (CAS = create a superstar). UTF-16 text search in all
  uncompressed pacs (`string.pac`, `string_pf.pac`, `menu.pac`, ...) found nothing about stories/scenarios.

**Not checked (cannot be, yet):** 337 of the 404 pacs (including `createmode.pac`, `sas.pac`, `CAE.pac`, `evt\*`) and
`default.xex`/`default.xexp` are compressed (XCTD `0x0FF512ED` for pacs, XEX2 LZX for the exe), so a strings search
over them says nothing. The generated C++ has no string data (only `sub_8xxxxxxx` code), so engine functions cannot be
matched to strings from it. Missing tools: an XCTD decoder (framing after the 8-byte `0FF512ED 01000000` header is not
documented; first attempt to read it by eye failed) and an XEX unpacker (the SDK only does it in the loader).
Ways to get there: (a) dump the decompressed image and the pacs from guest memory while the game runs (needs the PC;
`memtrap.cpp` in `port/tools/dev` is a starting point); (b) reverse the game's own XCTD routine and write a Python/C
decoder.

**Estimate (honest, from the little we know):** the strongest evidence is negative. 2K15's own menus have no story
entry and the only trace is a stats counter name, so the scenes, texts and save format of 2K14's Create a Story are
most likely absent, not just hidden. Re-enabling it would mean rebuilding the mode (menu scenes, editor logic, save
format, localisation) from scratch against recompiled code: months of work, not a toggle. Cheaper alternatives: none
known. Next step if wanted: item (a) above, to confirm that no editor scenes exist in `createmode.pac` / `menu*.pac`.

### Keyboard text entry: done on the Xenos exe (2026-10-27, Perf, `port/src/text_entry_kbd.cpp`)
- 2K15 does not call `XamShowKeyboardUI` for its text fields (CAW name, Roster Application Form: entrance, abbreviated, ring announcer, commentary, hometown names...): it has its own on-screen letter grid, like WWE '12. (There is no Create a Story in 2K15; earlier notes saying so are wrong.)
- Found without WWE '12's code, with `port/tools/dev/memtrap.cpp` (new dev tool, compile with clang-cl: `scan <pid> <text>` finds a typed marker in the game's memory, `trap <pid> <s> <hex host addr>` attaches as a debugger, sets PAGE_GUARD on the page and logs RIP + return addresses of every read/write; symbolize RIPs with `llvm-symbolizer --obj wwe2k15.exe` at `rip - image base + 0x140000000`; the guest memory is mapped at host 0x100000000 + guest address, plus aliases). Game memory is also readable from Python with ReadProcessMemory (guest = host - 0x100000000, big-endian).
- TU4 functions: insert `sub_828A2CA8(editor, const char* s, 1, 0)`; button handler `sub_828A6478(editor, code)` (code 7 = letter cell, 14 = BACK); text widget draw `sub_82333D98(screen, widget)` every frame. The editor is `screen - 0x770` (editor A4BD5440, screen A4BD5BB0); its line text pointers are at `editor+0xECC` (8 of them), and a grid line is the widget whose `[widget+0xA4]` equals one of them; `[editor+44]` != 0 and cursor `[editor+3460]` are sanity checks. The first typed letter replaces the default text (the game's own behaviour, the pad does the same).
- The module (both exes, cvar `wwe2k15_kbd` default true, `wwe2k15_kbd_log` probe) queues `OnKeyChar` text (z-1000 window listener: AZERTY, Shift, AltGr, repeat; accents become the plain letter), keeps the typing keys away from `mnk_mode` while the grid is up, and replays the queue from the draw hook on the game thread through the two functions above. Tested by the user on the Xenos exe in the Roster Application Form name field; the native exe builds the same file but is not tested yet.
- Test path (nav.ps1): title ENTER, two SPACE (attention screens), `S` x4 = CREATIONS, SPACE x4 (submenu, SUPERSTAR > NEW, template, editor), `1` (LB) = OTHER tab, `S` x7 = ACCEPT, SPACE, `LEFT` = YES (needs `--keybind_dpad_*` keys), SPACE = the Roster Application Form; SPACE on a field opens the grid. The game window must be in front: with the user at the PC, ask them to click it first (Windows refuses a background `SetForegroundWindow`).

### Update 2026-10-27: compressed pacs decoded, Story Designer leftovers found (Mods)

Decoder: WWE '12's `port/src/modmaker/svrfmt/xcompress.cpp` (XMemCompress `0x0FF512ED`: header, chunk-size table,
32 KB LZX frames, libmspack `lzxd`) built as a tiny command-line tool outside the repo (`C:\Dev\work_2k15_unpacked\_tool`,
`xdec.exe in out`). All 337 compressed pacs of TU4 + TU decode without error into `C:\Dev\work_2k15_unpacked`
(3.7 GB, not in Git); the results are `EPK8` containers (the uncompressed ones are `EPAC`). The earlier "cannot read
compressed data" limit above is lifted for pacs; `default.xex` is still packed (no unpacker yet).

What the full search (ASCII + UTF-16, all pacs) shows:
- **`pac\menu\sas.pac` (decoded 106 KB) is a table of 159 "Story Designer" commentary cue names**
  (`SVR11_Cole_StoryDesigner_Rivalry_Match_563`, `..._Made_Cage_Match`, `..._Old_Rivals_Match`, `..._Rematch_Match`,
  `..._Best_of_Series_*`, `..._Brand_War_Match`, `..._Surprised_Cutscene`, ...; Cole/King lines). That is SmackDown vs.
  Raw 2011's Story Designer commentary, still shipped.
- **`sound\Game_Sound_M.pck` holds the audio**: 202 WAV clips with cue labels `SVR11_*_StoryDesigner_*` (Cole/King).
  `Comm.pck` and `Game_Sound_E_S.pck` have none.
- `pac\menu\menu.pac` stats counter `BASIC_CREATE_STORY_COUNT` (see above); `MnUIHD/SD.pac` has a widget label
  "New Story"-ish next to the match-type list (text truncated; not confirmed as a story entry). `com.pac` has an AI
  parameter `DefRivals`; `evt\Winning01.pac` a camera named "Story Audience Camera" (Universe/Winning event).
- No story editor scenes, story text, feud/storyline data or story save format found anywhere in the decoded pacs
  (`createmode.pac` is only the create-mode UI; names `feud`/`rival` elsewhere are Universe-mode rival tron/appear
  events and random bytes).
- Engine side: still not checked (needs `default.xex` unpacked: the SDK loader unpacks it in memory; a standalone
  extractor or a guest-memory dump is the next step, then look for xrefs to the strings `StoryDesigner` / `sas.pac`).

Revised estimate: the 2011/2K14-era Story Designer **commentary audio** and cue list survive, which is the least
costly part of the mode; the editor UI, story data model, scenes and save format do not appear in the data. Bringing
the mode back therefore still means rebuilding the editor, but the commentary could be reused. Unknown until the exe
is searched: whether story-related code is still linked.

- 2026-10-27, native exe tested (same module): typing, Shift/uppercase, accents (e-acute becomes E, c-cedilla becomes C: the game font is upper case ASCII), long names (stops at the limit), backspace and a second field (abbreviated name) all work; AltGr and the Xenos exe with the final backspace path were not re-tested. BACK now calls the grid's delete `sub_828A3670(editor, 1)` directly: the button path (`sub_828A6478` code 14 -> `sub_828A4910`) runs a short state machine and can drop presses that arrive while it runs. `nav.ps1` gained `TYPE:text` (SendKeys; `~e ~a ~c` = accented letters) and the key names `1 3 I K J`.

## 2026-10-28 (Perf) — Issue #11: crash after a Money in the Bank ladder match (Universe, native exe)
- Crash report (reporter's `crash_2026-10-27_19-19-37.txt`, v0.2.0-beta symbols' `wwe2k15_native.map`): access violation reading 0x10000001C (guest base + 0x1C, a NULL guest pointer) at `wwe2k15_native.exe+0x1AA6163`, inside the recompiled `sub_8253D490` (TU4). The function takes an object in r3, follows `[r3+28]`, `[r3+32]`, `[r3+36]` and `[[r3+2712]+28]` untested, then calls `sub_8253CF30`; it has about 10 call sites and returns nothing the callers use.
- Fix: `port/src/crash_guards.cpp` (both exes, cvar `wwe2k15_crash_guards`, default true) hooks `sub_8253D490`, checks those pointers and skips the call when one is NULL (logs "crash guard: sub_8253D490 skipped ..." for the first 5). The crash is in code shared with `wwe2k15.exe`, so the Xenos exe is protected too. Not reproduced (needs a Universe Money in the Bank match); the build boots to the title screen. If the log line appears for a tester, the skipped call might leave the match state half updated: ask for the log.
- Symbolizing a crash from a release: `crash_*.txt` gives `exe+RVA`; with the release's `.map` the function is the last public symbol at or below `0x140000000 + RVA`; for generated functions (`sub_8xxxxxxx`) read `port/generated/default/wwe2k15_recomp.*.cpp` (the PPC mnemonics are in comments).

## 2026-10-28 (Perf) — Issue #9: post-match replay (free space reported to the game)
- 2K15 has the same replay file name as WWE '12 (`Spectacular...rps` string in the game's data) and the same cause is likely: the SDK's host-folder device reported a fixed 64 MiB free (`HostPathDevice`: 128K units x 1 sector x 512 B), and the game wants about 150 MB free on `cache:` before it creates its replay file; below that it turns the highlights/replay off. Evidence: `Documents\wwe2k15\xbox_cache` only held `CAR.cac` and `EditEx.cac` after many matches.
- Fix: `port/patches/rexglue-sdk-freespace.patch` (taken from WWE '12 PC, same SDK commit, applies cleanly): the device reports the host disk's real size and free space. SDK rebuilt and installed, both exes relinked. Result on the first launch with it: `xbox_cache\Spectacular.rps` (157 286 400 bytes) is created at startup next to the two .cac files.
- Not verified in a played match: after a match, MATCH HIGHLIGHTS must be selectable and the replay must play (Xenos and native). To check by hand (a full match is needed; the replay file only proves the game now accepts the volume).
- 2026-10-28 check in a played native match (Cena vs Reigns, native exe, new SDK): the in-match instant replay ("REPLAY" tag with the "redbox BIG MOMENT" sponsor bar) plays after the finish (screenshots `work/dev/dn28.png` to `dn30.png`, local, ignored by Git), `Spectacular.rps` (150 MB) is created in `xbox_cache`, and the post-match menu shows EXIT / REMATCH only (2K15's own menu; no MATCH HIGHLIGHTS entry in this exhibition flow). The Xenos exe was not replayed in a match (the user came back to the PC); the same SDK change applies to it.

### Native pipeline cache: effect from existing logs (2026-10-28, Perf, no new run)
- The native `[load]` lines count pipelines built during loading. Over the native logs of 2026-10-27/28 (cold and warm cache alike) they show 0 to 12 pipelines built and 0 to 98 ms in total per run (for example 12 pipelines / 98 ms in the first run after the plume rebuild, 4 / 39 ms and 1 / 27 ms in others), nothing above 100 ms. With the native renderer the game's pipelines are few (about 600 shaders, a small set of states), so the persistent `VkPipelineCache` (`plume-pipeline-cache.patch`) saves little on this PC: its worth is on slow drivers (AMD 22.x, Intel) where one pipeline can cost tens of ms; that still needs a tester log (plume's own "pipeline cache saved ... ms in total" line goes to stderr, not the log file: route it to the log if a tester report is wanted).
- 2026-10-28, same check on the Xenos exe (`wwe2k15.exe`, new SDK): 1v1 lost by pin; "ROMAN REIGNS WINS" banner, then the instant replay ("REPLAY" tag + "redbox BIG MOMENT" bar, `work/dev/xr12.png` to `xr16.png`), victory scenes, then the EXIT / REMATCH menu. So the replay works on both exes.
- The label "MATCH HIGHLIGHTS" exists in the game's memory (ASCII, one string-table copy), so 2K15 has that post-match entry, but it is not shown in this Exhibition menu (WWE '12 greys it when no highlight moment was recorded). Open question, low priority: which condition shows it in 2K15 (match type or mode, or the highlight recorder `sub_821EE520`-like function); to find by a memtrap read trap on that string when the post-match menu is up.

## 2026-10-28 (Perf): memory in the attract-mode demo match (RTX 5070 Ti, game on screen 2, user playing another game)
`native_vs_xenos.sh` now prints a `mem:` line. Results (all cores, default GPU, ~100 s after launch):
- native: working set 1.13 GB, private bytes 1.72 GB, renderer VRAM use 361 MB (`[perf] vram 361 / 12796 MB`).
- Xenos (host RT path): working set 1.35 GB, private 2.35 GB. Per-process VRAM not read (`nvidia-smi` gives N/A under WDDM; use the `\GPU Process Memory(*)\Dedicated Usage` counter next time).
- A 4 GB RAM PC fits the native exe (about 1.7 GB private + Windows); Xenos is tighter (2.35 GB). The 512 MB guest memory is part of both.
- fps in these runs (native 39-58, Xenos 21-56) are NOT comparable with earlier tables: the user was playing a game on the same GPU.

## 2026-10-28 (Perf): AMD APU freeze "no frame presented for 20 s" (player report, Xenos, host RT path, amdvlk 25.8.1)
Report analysis (`freeze_2026-10-28_20-46-11`): one sample only. The unnamed amdvlk64 thread (15.2 s CPU) is parked in a wait (`ntdll+0x161DD4`, same as idle threads), the 16 "Vulkan Pipelines" workers are idle, GPU Commands waits. The 15 s are cumulative thread CPU, not proof of a compile at that instant. The attached log (`wwe2k15_004`) is the later, healthy session (60 fps, 10 pipelines from storage, 0 skipped): it does not contain the stall.
Code path (`VulkanPipelineCache::ConfigurePipeline`, SDK `src/graphics/vulkan/pipeline_cache.cpp`): `async_shader_compilation` is true in our toml, but the async path (placeholder pixel shader + worker thread) is used only when the draw HAS a pixel shader. Draws without one (depth-only / shadow passes) and pipelines whose stored entry is still null are created SYNCHRONOUSLY on the "GPU Commands" thread (`EnsurePipelineCreated`), which blocks presentation for the whole driver compile. Not skipped on AMD specifically; AMD's compiler is just slower on a cold cache, and an APU CPU slower still.
Cold-cache reproduction on this PC (AMD iGPU, Xenos host RT, scratch copy `work/coldtest` without `cache\`, demo match, user playing another game): ~270 pipelines created when the match starts; windows of 5 s with max gap 873 ms, 720 ms, 2198 ms (fps 43 / 43 / 19), then steady. Second run on the same cache (150 pipelines replayed from storage at startup): the match start shows one 613 ms gap instead. So a persistent cache shrinks the stall but a sync-compiled pipeline missing from it still hitches. 20 s was not reproduced (this iGPU compiles fast).
Possible fixes (not done): (1) compile VS-only pipelines in the background and skip the draw until ready, as is done for placeholder pixel shaders; (2) more complete pre-warming (storage already replays at startup on the worker threads; a shipped stored-pipeline list would be game data-free but needs per-GPU compile anyway); (3) the driver-level VkPipelineCache of the native exe (`plume-pipeline-cache.patch`) has no equivalent in the Xenos plugin yet (`rexglue-sdk-pipeline-cache.patch` only if present in 0.2.1: check).
Ask the player for the freeze_*.txt of the stalled session AND its matching log (the log of that same run, not of a later one).

## 2026-10-28 (Perf): pixel-less pipelines built in the background (Xenos plugin)
SDK patch `rexglue-sdk-async-pixelless-pipelines.patch`, cvar `vulkan_async_pixelless_pipelines` (default true; needs `async_shader_compilation`). In `VulkanPipelineCache::ConfigurePipeline`, a draw without a pixel shader (depth / shadow passes) and not `rasterizer_discard` (vertex-memexport draws stay synchronous so their results are never lost) no longer compiles on the GPU Commands thread: the entry is flagged pending (`is_placeholder` with no VkPipeline), the real build is queued to the "Vulkan Pipelines" workers, and `IssueDraw` skips that draw until it exists. Unlike a real placeholder it does not mark the frame incomplete, so the frame is still presented (a shadow may be missing for a few frames). A failed background build clears the flag (the next draw retries). Null stored pipelines WITH a pixel shader stay synchronous (the startup storage replay builds them before the first draw).
Test (AMD iGPU, Xenos host RT, demo match, scratch copy, user playing another game): cold cache max frame gap at match start 182 ms (was 873 / 720 / 2198 ms, ~280 pipelines created); warm cache max gap 115 ms (was 613 ms); no error in the log, no device lost. Not verified visually (screen capture of the game window came back blank): check shadows / depth passes in a real match; switch off with `vulkan_async_pixelless_pipelines = false` in `wwe2k15.toml`. NVIDIA FSI path not run (the code is path independent: it only concerns pipeline creation). Correction to the entry above: the Xenos plugin DOES have a driver VkPipelineCache (`rexglue-sdk-pipeline-cache.patch`, `driver_pipeline_cache_`).

## 2026-10-28 (Perf): native exe first launch with an empty cache (scratch copy, AMD/NVIDIA default GPU)
Scratch copy needs `wwe2k15_native.exe`, `rexgpu-xenos.dll`, `rexruntime.dll`, `dxcompiler.dll`, `wwe2k15.toml` (without the Xenos DLL the native exe stays alive without a window and logs "GPU plugin 'xenos' not found"). With no `cache\` folder: first frames after ~6 s of log time, steady 60 fps from the start (worst early gap 77 ms, then 18-19 ms), no visible shader preparation at the title screen; afterwards `cache\` holds only 7.3 MB (`native_shaders.bin` + the driver `.vk.pcache`). Nothing to show the player at the title screen, so no progress UI is needed there. Not measured: the first match with an empty cache (the attract-mode demo needs a played match in the same install, so the scratch copy never reached it) and the 2-core 6-man / Elimination Chamber and real loading-screen timings: they need key presses (menus), which would steal focus from the user's game; do them in a slot where the user is away.

## 2026-10-28 (Perf): first match with an empty cache, and 2-core match, native vs Xenos (RTX 5070 Ti, 0.2.2 build; the user's own game was NOT running on this GPU from 21:10)
`ab3.sh` (title -> 1v1 match with random picks, `--monitor=2`), CPU measured 150 s into the match. Scratch copies without `cache\` for the cold runs.
| run | CPU in match | last 12 pacing windows | notes |
| native, cold cache | 53 % of one core | 30 fps (entrance) then 58-60 fps, worst gap 45 ms | no pipeline stall; cache ends small |
| Xenos host RT, cold cache | 101 % | 30 -> 60 fps, one gap 105 ms | 560 pipelines created during the run (pixel-less ones in the background) |
| native, 2 cores | 59 % | 60 fps, worst gap 66 ms | main game thread 21 %, GPU Commands 7 % |
| Xenos, 2 cores | 113 % | 60 fps, one gap 107 ms, then 21-34 ms | GPU Commands thread 43 % |
Conclusion: a 1v1 match holds 60 fps on 2 logical cores with both exes (the GPU is the strong NVIDIA one here); native uses about half the CPU of Xenos. The 30 fps windows are the game's own entrance scenes. Not done: 6-man / Elimination Chamber (no key script for the roster screens), a real loading-screen timing (needs a loading-screen sampler), the same on the AMD iGPU with a match driven by keys.

## 2026-10-28 (Perf): "stuck loading, no PRESS START" with no controller: first look (incomplete)
This PC has an Xbox One pad registered with SDL. `--mnk_mode=false` WITH the pad: native shows the title with "PRESS START BUTTON" at ~50 s (Xenos shows the attract-mode demo with "Press START button" by ~75 s). With the pad hidden from SDL (`SDL_GAMECONTROLLER_IGNORE_DEVICES=0x045E/0x02FF`, log has 0 "OnControllerDeviceAdded"), native at 55 s shows the loading splash (The Miz screen), not the title prompt; frames run at 60 fps, no error. Only one 55 s sample: not yet known if the prompt ever appears without a pad (a tester saw 3 min at the title). Next: same setup for 4-5 min with a screenshot every 30 s, both exes, and read what XamInputGetState returns (connected flag) in the title's code. Screenshots: work/dev/nopad_*.png, nopad3_native.png.

## 2026-10-28 (Perf): "no PRESS START" with no controller: result
Setup: `--mnk_mode=false`, the pad hidden from SDL (`SDL_GAMECONTROLLER_IGNORE_DEVICES=0x045E/0x02FF`, log: 0 controllers added), both exes, screenshot every 30 s (4.5 min native, 3 min Xenos; `work/dev/nl_sheet_wwe2k15_native.png`, `nx_sheet.png`). Result: the title shows "PRESS START BUTTON" on both exes (first screenshot at 30 s), then cycles loading splash (The Miz) -> attract demo ("Press START button" in the demo bar) -> title again. 60 fps, no error. So the game does NOT wait for a connected pad: the prompt is there, but nothing can answer it when keyboard mode is off and no pad exists, which looks like "stuck". Launcher advice: if SDL reports no game controller at start, enable keyboard mode automatically (or show a one-line hint "No controller found: keyboard mode enabled"). Not tested: a PlayStation pad (SDL maps it as a controller; DS4/DualSense under Steam Input or without a mapping may not register: ask the tester for the log lines "SDL OnControllerDeviceAdded").

## 2026-10-30 (Perf): ideas from Jarrod's WWE 2K14 port (BSD-3-Clause, github.com/Jarrodfeng/wwe2k14-recomp): job hand-off hang, no-audio crash
1) Few-core hang. 2K15 has the same function as 2K14's `job_dispatch_fix.h`: `sub_8261E230` (TU4; found by its shape): `lwz r31,[0x836F9024]` (dispatcher object), `[obj+104]` go event, `stw 1,[obj+100]` (pending), SetEvent wrapper `sub_82262300` on the go event, then ResetEvent wrapper `sub_82B89838` on `[obj+108]` (done). On few cores the woken helper can finish and signal done before the late reset wipes it; the waiter then waits forever. `port/src/job_dispatch_fix.cpp` (both exes) hooks it and does reset -> pending -> set. cvar `wwe2k15_job_reset_first` (default true; false = original order). Log line once: "job dispatch: done event cleared before waking the helper". Verified only that it is active and that 2-core matches (native and Xenos, entrance included) run through without a freeze; the original freeze was never reproduced here, so there is no before/after proof. Credit: Jarrod's file named in the source header (his BSD-3 notice must be listed in THIRD_PARTY.md by Main if code was copied: none was, the idea and the field layout only).
2) No audio device. SDK patch `rexglue-sdk-silent-audio.patch` (`src/audio/sdl/sdl_audio_system.cpp`): when SDL cannot open a device (`SDL_InitSubSystem` or `SDL_OpenAudioDeviceStream` fails) a `SilentAudioDriver` is used instead of returning an error to the game (which would then submit frames to a missing client): a thread releases the client semaphore every 5.333 ms (max 4 frames outstanding), `SubmitFrame` only counts. Do not sleep in `SubmitFrame`: it runs under the audio system's global lock (a first version that slept there dropped the game to 35-42 fps). Test: env `SDL_AUDIODRIVER=bogus` -> log "no audio device could be opened: the game runs without sound", 60 fps on both exes.
3) Observed regression to chase: demo match on 2 logical cores, native, warm caches: 2026-10-27 matrix row 60 fps at 102 % of a core; 2026-10-30 26 fps at 179 % (main game thread 54 % vs 30 %, AK::EventManager 19 %), with `wwe2k15_job_reset_first` true or false (so not this change), 609 native shaders loaded (no conversion), no "draw waited" lines. Suspects: a change in the last 2 days (FXAA present, pso_recorder pipelines.bin replay at start, mnk, R16G16 render targets). Needs a bisect with an older exe.

## 2026-10-30 (Perf): 2-core regression = the build dir lost its release flags (not code)
Bisect: 0.2.4 release exe (65b6971) at 2 logical cores, native demo match: 60 fps at 105 % of a core. Current head: 26 fps at 179 %. Swapping parts (scratch dirs): head exe + 0.2.4 `rexruntime.dll` slow, 0.2.4 exe + head runtime fast, so the exe. Candidates in the code (job-dispatch hook, Rendu's draw-wait for shaders: new cvar `svr_wait_for_shader` in guest_shaders.cpp, default true, A/B no difference) were not it. Profile of the slow run: the hot loop is `CopyByteSwap32Impl` compiled with stack spills everywhere (-O0 code). `CMakeCache.txt` of `port/out/build/win-amd64-release` had `CMAKE_CXX_FLAGS_RELEASE` empty (rewritten Oct 30 ~16:23 by a hand-run `cmake -S port -B ...` without the preset), so no `/O2` anywhere, even on the generated recompiled code. Fix: `build.ps1` now passes `-DCMAKE_C_FLAGS_RELEASE` / `-DCMAKE_CXX_FLAGS_RELEASE="/O2 /Ob2 /DNDEBUG"` explicitly; full rebuild (17 min). After: native 2 cores, demo match: 60 fps at 81 % of a core (worst gap 21 ms); Xenos 2 cores 51-57 fps at 114 %. RULE: never run `cmake -B out/build/win-amd64-release` by hand; use `port\tools\build.ps1` only. CHECK before packaging: `grep CMAKE_CXX_FLAGS_RELEASE port/out/build/win-amd64-release/CMakeCache.txt` must show `/O2 /Ob2 /DNDEBUG`. `sampler.ps1` takes `-proc wwe2k15_native` for the native exe.

## 2026-10-30 (Perf): background threads below normal priority (idea from Jarrod's background_speed.h)
Xenos: SDK patch `rexglue-sdk-pipeline-threads-low-priority.patch` (applies after the other patches; cvar `vulkan_pipeline_creation_low_priority`, default true, restart): the runtime "Vulkan Pipelines" workers run at THREAD_PRIORITY_BELOW_NORMAL (the startup storage replay keeps normal priority: nothing else runs yet). Native: the shader conversion workers (`wwe2k15_shader_cache.cpp`) set BELOW_NORMAL, cvar `wwe2k15_shader_low_priority` (default true). A/B on 2 logical cores, cold cache scratch copies, attract-mode demo match (same run, cvar false vs true): Xenos 58.4 vs 58.0 mean fps, worst gap 301 vs 279 ms, one gap >100 ms in both; native 59.87 vs 59.88 fps, worst gap 86 ms in both. No measurable change here (the demo needs few new pipelines and shaders); kept on because it can only help when game threads and builders compete, and it costs nothing. Late-frame handling at scene starts: not applicable, the 30 fps windows at entrances are the game's own 30 fps entrance scenes (log "title fps" 30/60), not slow motion. A "PREPARING SHADERS" step is not needed on the native path (cold native launch reaches 60 fps in 6 s, conversion runs in the background and already logs its progress) nor on Xenos (cold run: ~280 pipelines, worst gap 182 ms since the pixel-less change).

## 2026-10-30 (Perf): item 4, CPU profile of the attract-mode demo match (O2 build, all cores, no key presses)
Tools: `sampler.ps1 -proc wwe2k15_native` plus an awk aggregator over `wwe2k15_native.map` (work/dev/agg.awk) for the exe, `llvm-symbolizer` with `rexgpu-xenos.pdb` at 0x180000000 for the plugin. The game is lightly loaded: native 1v1 = about 80-115 % of ONE core in total at 60 fps, Xenos about 114 %. Findings:
- Native, busy samples (10 % of all samples; the rest is threads waiting): flat profile. Top: `UploadPixelShaderConstants` / `UploadVertexShaderConstants` / `UploadSharedConstants` together about 10 % of busy samples (the byte-swap/denormal copy loop), then guest code: `sub_82B0F440` (a 12-instruction float-to-half pack helper, `vpkd3d128`, called from 8 places) about 3.6 %, `sub_8266C408` (matrix transform, `vmsum4fp128`) 3.4 %, and the CPU vertex-skinning family `sub_82477F80`, `sub_824780C0`, `sub_824782E0`, `sub_82478590`, `sub_82479010`, `sub_824789E0` (they call the half-pack helper and step 28-byte vertex records, the same loop Jarrod ported to native code in 2K14 as `native_skin.h`, `sub_82508738` there) about 3-4 % together.
- Xenos GPU Commands thread: 47 % busy in the demo, of which only about a quarter is not waiting; no hot spot: `ExecutePacket`, `IssueDraw`, `UpdateBindings`, `RenderTargetCache::ChangeOwnership`, `UpdateSystemConstantValues` each 1-2 % of the thread's samples, the NVIDIA driver (`nvoglv64`) about 6 %.
Conclusion: no single CPU hot spot is worth a risky port now. A native skinning loop (strictly bit-identical, with the register/stack leftovers Jarrod had to replay) would cut the skinning part by about 40 %, i.e. about 1-2 % of one core in a 1v1; it only matters with 6+ wrestlers on a weak CPU. Worth doing only after a profile of a 6-man / Elimination Chamber (needs keys: user-away slot). Possible cheap win first: the constant upload copy loops (`CopyByteSwap32Impl`) with SSE/AVX2 byte-swap (`pshufb`), measure on the 2-core run. Crowd draw batching could not be assessed (the demo crowd shots are rare in the samples).

## 2026-10-30 (Perf): byte-swap vectorisation of the constant upload copy: no gain, not applied
Microbenchmark `port/tools/dev/bench_byteswap.cpp` (clang -O2, x86-64-v2): the existing SSE2 loop (`CopyByteSwap32Impl`: shift/or + two 16-bit shuffles + NaN flush) against an SSSE3 `pshufb` version, bit-identical on every size 0..4096 and 4 source misalignments (0 mismatches). Speed: 256 B 9.6 vs 9.4 ns, 1 KiB 35.2 vs 29.3 ns, 4 KiB 109.7 vs 110.1 ns per call (the loop is bound by load/store throughput, about 37 B/ns). At about 300 draws per frame that is about 30 us per frame in total, so the change would save nothing measurable; the "hot loop" seen earlier in the profile was the -O0 build. Left as is (no cvar added). The upload functions' 10 % of busy samples in the O2 profile is the per-draw constant bookkeeping, not the copy.


## 2026-10-30 (Rendu): Xenos-path texture-building draws no longer skipped while their pipeline compiles; native partial clears
1) Xenos (blank / white DLC wrestlers, #10 #12 #15 #17). With `async_shader_compilation = true`, a draw whose pipeline is not built yet gets a placeholder pipeline and `IssueDraw` returns without drawing (`VulkanCommandProcessor::IssueDraw`, "pipeline_is_placeholder"). For scene draws that costs a frame or two. But the game composes attire, skin and damage textures ONCE when a wrestler loads, through render targets that are then resolved (and read back for Superstar Threads); a skipped one is never redone, so the model stays white or blank until the next load. DLC / Showcase / created wrestlers bring pipelines the stored set does not have, which is why they were the ones hit. Same cause as Jarrod's 2K14 v0.2.1/v0.2.2 ("texture drawings never skipped"). Fix (SDK patch `rexglue-sdk-texture-draws-wait.patch`, cvar `vulkan_texture_draws_wait`, default true): a draw with a pixel shader that writes colour into a target whose scissor is NOT 16:9 (+-5 %, the same shape rule as the readback filter) builds its real pipeline at once (`VulkanPipelineCache::SetNextPipelineSynchronous`: no placeholder, no deferral, and a placeholder already in the cache is replaced by a synchronous build). Scene, shadow (pixel-less) and 16:9 post-effect passes keep the async path, so match stutter is unchanged. Log: "Texture draw built its pipeline at once: N ms (WxH target)" (first 32 waits of 2 ms or more). Cost: a one-off pause the first time a new wrestler's texture pipelines are built (stored after that). Switch off with `vulkan_texture_draws_wait = false`.
2) Native partial clears (dark pins #14 #16, Jarrod 2K14 v0.2.8 "tiny clear dropped"). Here the opposite was true: the native `D3DDevice_Clear` hook ignored the rects and cleared the WHOLE target. A partial clear of a texture the game builds in pieces (damage map, atlas) wiped the rest. Now the rects (up to 8, scaled to the host target with `SvrSurfaceScale`, clamped to the framebuffer) are passed to plume's `clearColor` / `clearDepthStencil`; unreadable rects clear nothing. Log: "Native: partial Clear flags ..., N rect(s)" (first 8). Whether 2K15 issues rect clears at all was not known (no draw log with clears on disk): the log line answers it.
Test (RTX, 2026-10-30): Xenos with a cold cache (shader/pipeline storage deleted), 1v1 match: 32+ "built its pipeline at once" lines of 2-6 ms each (targets 256x256, 512x512, 1024x512, 384x64...), match at 60 fps (max gap 19 ms), wrestlers fully textured. Native 1v1: the game DOES issue partial clears (flags 0x1, one rect 0,0-528,512 every frame at the title), match at 60 fps, picture normal. Not seen here: a DLC wrestler that used to be white, a pin close-up (needs a reporter). Also native `svr_render_scale` 360 (0.5x) and 480 (2/3x) for the launcher's new choices: built, not run in game.

## 2026-10-30 (Perf) Elimination Chamber 6-man, native vs Xenos, all cores vs 2 cores (scripted)
`port/tools/dev/chamber.sh` (title -> Exhibition -> 6-MAN -> ELIMINATION CHAMBER -> random wrestlers -> PLAY; verified by screenshots).
Key path lessons: at +90 s the game is still in the intro videos (first ENTER skips them), the title needs a second ENTER, then an
"Xbox Live" Attention box needs SPACE; in the rules list S once = Elimination Chamber, then SPACE, SPACE, SPACE. An earlier series
was invalid (stuck at the title, the demo match was measured instead).
Same random-wrestler picks differ per run, so +-15 % CPU noise is expected. Cold-ish shader cache, RTX 5070 Ti, game on --monitor=2.

| case | load (PLAY -> gameplay) | fps | worst gap | CPU (30 s, % of one core) |
|---|---|---|---|---|
| native, all cores | 9-12 s | 60 | 20-29 ms | 86 |
| Xenos, all cores | 9-12 s | 60 | 18-34 ms | 101 |
| native, 2 cores | 9-12 s | 60 | 23-31 ms | 110 |
| Xenos, 2 cores | 9-12 s | 60 (one 56.6 dip, 50 ms gap) | 19-50 ms | 106 |

Load time is the same on both renderers (3 s screenshot resolution); the first gameplay frame is on screen at 12 s at the latest.
Conclusion: native holds 60 fps in a 6-man Chamber on 2 cores at about the Xenos CPU cost, with no worse gaps: no obstacle to
making it the default on this criterion. Not tested: weak GPUs, cold native shader cache in the first match.

## 2026-11-01 (Perf) AMD iGPU, Xenos exe, demo match, 2nd screen now 2560x1440 (not a regression)
`native_vs_xenos.sh`, `--vulkan_device=1 --monitor=2`, cold cache. Last six 5 s pacing lines (fps, worst gap):
| exe / setting | fps | worst gap |
|---|---|---|
| current tu4 (7f5a19f), resolution_scale=1 (720p) | 21-32 | 83-102 ms |
| current tu4, resolution_scale=2 (1440p) | 8.5-10 | 100-350 ms |
| 0.2.5 release exe (before 7f5a19f), scale 1 | 22-38 | 51-84 ms |
| 0.2.5 release exe, scale 2 | 8.5-10 | 118-333 ms |
| current tu4, scale 1, `vulkan_texture_draws_wait=false` | 20-33 | 51-84 ms |
Same numbers with the old exe and without the texture-draws wait: 7f5a19f is NOT the cause. The cost scales with the render size
(1440p = 3x slower than 720p) and even 720p is far from the 60 fps of the old 1080p-screen runs, so the iGPU is limited by the
2560x1440 screen output (swapchain/present/memory bandwidth shared with the CPU) on top of the internal resolution; the exe makes a
2560x1440 swapchain on either monitor now. Not isolated further (no 1080p output available). Native on this iGPU: 60 fps.

## 2026-11-01 (Perf) Native renderer on the AMD iGPU (Radeon Graphics, Vulkan 1.4), demo match, cold cache, 2nd screen 2560x1440
`native_vs_xenos.sh ... native --monitor=2 --svr_gpu_device="AMD Radeon(TM) Graphics" --svr_render_scale=N` (GPU confirmed in the log):
| render height | fps | worst gap | CPU (% of one core) | work ms/frame (avg) | gpu wait |
|---|---|---|---|---|---|
| 1080 | 59.6-60 | 32-36 ms | 80 | 5.1-5.5 | 0.4 ms |
| 720 | 60 | 19-32 ms | 78 | 5.7-7.6 | 0 |
| 540 | 60 | 26-29 ms | 83 | 4.4 | 0 |
| 480 | 60 | 25-29 ms | 68 | 4.2 | 0 |
The native renderer holds 60 fps on this iGPU even at 1080p (GPU not the limit: gpu wait ~0), where the Xenos exe gets 9-32 fps.
540p/480p are therefore only needed on much weaker GPUs; they cost nothing here. Scripts take about 85 s to the demo match.

Same day, Elimination Chamber 6-man, native, AMD iGPU (default render size, `chamber.sh ig_ch_n ... --svr_gpu_device="AMD Radeon(TM) Graphics"`):
loading screen about 10-13 s after PLAY, then 59.9 fps, worst gap 35-38 ms, CPU 85 % of one core, work 4.0-4.4 ms/frame, gpu wait 0, 1 hitch
over 25 ms per 10 s. The iGPU is not a limit for the native renderer in the heaviest mode either.

## 2026-11-01 (Perf) Chamber loading screen profile, native renderer (`chamber.sh` with `LOADPROF=cpu|samp|stack`)
- 14 s after PLAY: busiest game thread 14 % of a core, GPU thread 8 %, whole process under 50 % of a core: the load is NOT CPU bound.
- RIP samples (6 busiest threads, 5352 samples): 96.7 % in ntdll (waits), 2.4 % game code, 0.5 % NVIDIA driver.
- Stack scan: the main game thread and most helper threads sit in the guest wait wrapper `sub_82263CA0` (event waits through
  `sub_82262300` / `sub_82B36418`), i.e. they move in step with frames: same behaviour as WWE '12, where the loader works only a
  few ms per 16.7 ms frame (WWE '12 fix: raise the loader's per-frame budget, float at this+196, hook of `sub_82819258`,
  load 12 s -> 6 s; see wwe12-pc `src/native/wwe12_loading.cpp`).
- Not found yet: the 2K15 loader's budget function. A shape search of the generated code (functions with a timebase read, `+196` and
  `+200` offsets, float compare) gives no clear candidate: only 3 functions (`sub_83128258`, `sub_83127FE8`, `sub_83127E50`, library
  area) have `+196` and a timebase read and they look unrelated. Next step would be to find which thread is the loader (thread
  names in the stack scan are generic `XThread...`) by logging calls of candidate wait functions during the loading screen.
`stackscan.ps1` now takes the process from `SCAN_PROC` (native exe).

## 2026-11-01 (Perf) Chamber loading: state of the loader-budget work (stopped for the day, nothing shipped)
Tested (native, Chamber 6-man, loading ~10-13 s at 60 fps):
- `--vsync=false --bd_vsync=false` (SDK guest vblank 1 kHz, swap chain vsync off): loading unchanged, game still 60 fps.
- plus a dev cvar `svr_fps_limit=0` (removes `PaceFrame`'s 60 fps sleep in `reblue/gpu/present.cpp`): still exactly 60 fps, same loading.
  So neither the SDK vblank nor the native present cap is what holds the game at 60: the guest game paces itself (its timing struct
  at 0x838DC7A8, ms per frame at +40, `sub_82AB14C8` SetFrameRate; swap `sub_82BADF20` runs on thread F8000058 which was the busiest
  game thread during the load, 14 %). The experiment patch is `work/dev/exp_svr_fps_limit.patch` (not committed, source reverted).
- A shape search for the WWE '12 loader-budget function (float at this+196, timebase at +200) found no match in the TU4 code.
Remaining ideas: (1) find where the game waits for its frame time (probably in the swap/begin-frame code near `sub_82BADF20`,
sub_82BA* / sub_82BB*, comparing against the +40 ms value) and shorten that wait only during loading screens, with the WWE '12
"turbo" detection (loading-screen classes, `Wwe12LoadTurboSkipPresent()` stub already exists in `wwe2k15_native_stubs.cpp`);
(2) find the loader thread by logging guest wait calls (`sub_82263CA0`) per thread during the load. Needs the PC for runs; start from
`chamber.sh` with `LOADPROF=samp|cpu|stack`. Build state: tu4 builds fine, no uncommitted source changes.

## 2026-11-02 (Rendu): #24 "Invalid UTF-8" crash, #27 log reading
1) #24 (Intel, 2 cores, native, 0.2.5): "[FATAL] Dispatch thread: deferred completion threw 'Invalid UTF-8'" about 24 s after start (title / save load, not in a match). The SDK's kernel dispatch thread runs overlapped XAM completions (XamContentCreate, XamEnumerate, XamShow*UI); an exception there was made fatal on purpose. 'Invalid UTF-8' is utfcpp's exception from the rex UTF-8 path helpers. The only guest-provided text on that path is the content file name (`XCONTENT_DATA::file_name_raw`, 42 chars, not always NUL-terminated per the SDK's own comment) turned into a host path. The reporter's host paths are plain ASCII. Exact trigger not proven (no stack). SDK patch `rexglue-sdk-deferred-completion-errors.patch`: (a) `XCONTENT_DATA::file_name()` stops at 42 chars with strnlen and turns bytes that are not valid UTF-8 into '_' (same raw name -> same folder); (b) an exception in a deferred completion is logged ("Deferred overlapped ...: completion threw '...', failing the call") and the call completes with X_ERROR_FUNCTION_FAILED instead of closing the game. Checked: native 1v1 from title with the save load, 60 fps, no error.
2) #27 (Radeon 610M, native, white wrestlers still): the log's "ConvertGuestFormat: unknown guest format 0xC000000F" lines are not a failure: `SvrResolveTexture` probes the raw format of a GPU-written texture (0xC0000000 tag | k_4_4_4_4 = 15, the wrestler skin composites) and falls back to 8:8:8:8 on purpose. The probe no longer logs (`ConvertGuestFormat(fmt, false)`). The same lines and the same 21-24 "native texture rejected ... dim=3 fmt=0x6 64x64" (a 64x64 cube) appear in my own native AMD iGPU runs, where Cena / Reigns are fully textured. The reporter's log: 609 shaders all from the cache (no conversion, so the shader-wait fix had nothing to wait for), 3 "pso: render-thread compile (miss)" lines (a one-off hitch each, not a missing draw), R16G16_UNORM supported, 2.6 GB VRAM. Cause of the white models not found from the log alone: needs the screenshots (which wrestlers, which parts).

3) #27 second look (with Main's reading of the screenshot: skin and tattoos textured, only the ATTIRE plain white). Native copies a work texture back to the game's memory (the CPU then compresses attires from it) only for the first 6 resolves "in a row", where a streak also counts resolves up to 30 frames apart. In the reporter's log EVERY write-back burst stops at exactly 6 (the 512x512 0xAF22A880 at each wrestler load, 6 each time), and the 2048x1024 attire target 0xAF3B3F50 is resolved every ~8 frames (about 140 ms apart on a Radeon 610M), so its later resolves count toward the limit and never reach memory: a half-built or empty attire is compressed. Same bug as Jarrod's WWE 2K14 v0.2.10 (limit 4 -> 32). Fix: cvar `svr_readback_streak` (default 32, was a fixed 6), and a target that passes the limit is read back once more when it rests (`g_deferred_readbacks`, 2 frames after its last resolve), so its final content always reaches memory. Log: "SvR target ...: WxH resolved on 33 frames in a row, read back when it rests" (first 16). Test (AMD iGPU here, native, 1v1): fps and hitches as before (60 fps in the match, one 260 ms window at load as before, 30 fps scenes unchanged), picture normal. The white attire itself was never reproduced here, so the fix is not confirmed on #27.

## 2026-11-02 (Perf) Chamber loading: what it is NOT (all measured on native, Chamber 6-man, ~12 s PLAY -> match, CPU idle)
Wait-time probe (hooks of `sub_82263CA0` = NtWaitForSingleObjectEx wrapper, `sub_82261FE0` = Sleep, `sub_82261BE0` = timebase read,
per guest caller every 5 s) and stack scans (`chamber.sh` with `LOADPROF=samp|cpu|stack|stackm|dump|draw|ts`):
- Threads: 97 % of samples in ntdll waits; per-frame barrier `sub_82B36418` (5 threads wait about one frame each); idle pollers
  `sub_82875860` (Sleep 16), `8299CB78` (Sleep 10), `827729B0` (Sleep 3), same rate before/during/after the load.
- No effect on the load time: `--vsync=false --bd_vsync=false`, `svr_fps_limit=0` (native present cap off), Sleep(16) of the
  `sub_82875860` poller shortened to 1 ms, and the SDK guest clock (`Clock::set_guest_time_scalar`) at 400 % for the first 6 s of
  the load (started by the game's loading-screen chooser `sub_82777320`, ended by a 3D scene of more than 400 draws or 6 s).
  An earlier "400 % makes the load 4x shorter" result was an artefact of my script (the match was already starting).
- Useful facts: `sub_82777320` is called exactly once per load, at PLAY (a clean START marker; strings /LOAD/IG%02d, GN, UN, NB, NX, ST...
  at 0x8202FF34-0x82030610); the draw log (F9, `SVR_DRAW_LOG`) shows a loading frame = 150-200 draws (shaders
  vs D4FEAC171E45DC84 ps 03F86C8911C6C750 x157, also used by menus) vs 750-950 in a match; the guest render thread loop is
  `sub_82AB05D8`, the swap `sub_82BADF20`.
- The WWE '12 recipe (loader budget, turbo with presents skipped) has no obvious equivalent: not found. Experiment code is kept
  outside Git in `work/dev/exp_loadturbo/` (wait_probe.cpp, load_turbo.cpp, hooks.patch), source reverted.
Dev tool changes committed: `chamber.sh` LOADPROF modes, `stackscan.ps1` (SCAN_PROC, SCAN_HITS), `nav.ps1` F9 key.

## 2026-11-02 (Perf) Native first launch on 2 cores (empty cache, scratch copy, affinity 0x3, `--wwe2k15_shader_threads=1` = what 0 gives on 2 cores)
- Shader conversion at boot (609 shaders): 16 s with 1 thread (2 s with 14 threads); the game starts at once, draws that need a shader
  wait (a few 13-34 ms waits only, 151 ms in total), the rest is skipped until ready.
- First Chamber after an empty cache: 17 s at about 30 fps (worst gap 35-57 ms) during the match load, then 60 fps. The same run with
  the cache filled (`ch2_n`, 2 cores) has 0 s under 45 fps: the cost is the driver building its pipelines at first use
  (`<cache>/*.vk.pcache` is saved for later launches). `[load] ... pipelines 0` does not count them.
- Memory: working set 1.19 GB, private 1.78 GB (Xenos exe 1.35 GB WS); no cheap win found.
- Not changed: only the very first match of a new install pays, later launches do not; a shipped cache is impossible (game/GPU
  dependent). Idea if it matters: prioritise shaders a waiting draw needs, and pre-create the pipelines recorded during the first
  match in the background after it.

4) #27 on 0.3.0 (reporter): attires still white ("mostly CM Punk and Randy Orton", base-game wrestlers), skin and tattoos textured; first launch, all 609 shaders converted 13 s before the match (shader wait not involved), the 32-resolve read-back limit active. What differs from every run here: the reporter's matches build 2048x1024 attire composites (target 0xAF3B3F50, fmt 8:8:8:8, then 1024x512 / 512x256 / 256x128 levels as separate targets, 18 lines per log, "now 2048x1024 (was another texture) -> rebuilt"), resolved 5 times about 105 ms apart and written back; my runs with the same wrestlers (Orton vs CM Punk, AMD iGPU here, native) never build a 2048x1024 target and their default attires render textured. So the white attires are most likely Superstar Threads (edited) attires, which the game composes on the GPU at 2048x1024 and compresses on the CPU (the user's guess too). The Threads editor itself (Adam Rose, AMD iGPU) recolours the attire live correctly (`work/dev/th_ed2.png`); a match with a saved Threads attire was not run yet (long menu path). Next: ask the reporter whether Punk / Orton wear edited Superstar Threads attires, and reproduce with a saved Threads attire in a match (native, AMD iGPU), watching the 2048x1024 write-back and the texture the attire is then sampled from.

5) #27 FOUND and fixed (2026-11-02, reproduced with the user's own Superstar Threads attire for Adam Rose, native, AMD iGPU at 1x): new debug cvar `svr_dump_readbacks` saves the read-back images (logs
eadback_*.rgba). The 2048x1024 attire composite was drawn only in its top-left 1280x720 (face, skin, the yellow trunks), the rest stayed white. The game draws the attire with the 1280x720 scene depth surface still bound (harmless in EDRAM); a Vulkan framebuffer is the size of its smallest attachment, so every draw was cut to 1280x720. At 2x (RTX, 1440p auto) the scaled depth is 2560x1440 and covered the attire, which is why only integrated GPUs (720p auto) showed it. Fix (`ResolveEffectiveTargets`, draw_framebuffer.cpp): a depth buffer smaller than the colour target is left out of the framebuffer (and of the pipeline formats, which come from the same function). Log: "Native: WxH depth smaller than the WxH colour target, drawn without it" (first 8). Confirmed by the user on screen: Adam Rose's Threads attire renders fully on the AMD iGPU. Also kept: the read-back now has a transfer->host barrier and invalidates the mapped memory (resolve.cpp), required by Vulkan for CPU reads, though it was not the cause here.

## 2026-11-02 (Perf) Entrances and victory scenes at 60 fps (cvar wwe2k15_60fps, default false)
- TU4 equivalents of WWE '12's mode functions: "drop to 30 (25)" = `sub_82AB1668`, "back to 60 (50)" = `sub_82AB1708`, SetFrameRate =
  `sub_82AB14C8` (struct 0x838DC7A8: +8 fps, +12 lock, +28/+32/+36/+60/+64 steps, +40 ms per frame). `framerate_hook.cpp` now skips the
  drop while `wwe2k15_60fps` is on (logic and presents both stay at 60, so the speed is right) and logs "[fps] game drops to 30 ... kept at 60" /
  "[fps] back to 60 after X s" for every scene; `Wwe2k15SceneAt60()` tells other code a scene runs at 60 instead of 30.
- Played by the user (native renderer, 1v1, `--wwe2k15_60fps=true`): "everything works" (entrances and victory scenes at 60 fps, speed right).
  Log: guest pacing 60.0 fps through every scene (worst gap 19-21 ms; 56.7 fps in one 5 s window), scenes of 23 s, 11 s and 78 s.
- Not done yet: belt/title and prop animation glitches at 60 (WWE '12: odd animation keys are wrong, fixed in the translation/rotation
  samplers); not checked by the user with a title match (Cena's belt). TU4 equivalents of WWE '12's sub_8248B898 / 8248B458 / 8248CE10 to find.
- Automated comparison 30 vs 60 (`port/tools/dev/entrance.sh`, screenshots every 5 s) is unreliable while someone works on the PC (keys refused
  without game focus, captures show the chat window).

Same day, later: the user checked a match with a champion's belt at 60 fps ("no bug, everything perfect"), so `wwe2k15_60fps` is now true by default
(separate commit, `--wwe2k15_60fps=false` restores the original 30). WWE '12's bone-sampler fix (odd animation keys) was not needed here: not looked for further.
The launcher chat is asked for an "Entrances at 60 fps" box (ticked by default, passes `--wwe2k15_60fps=false` when unticked).

## 2026-11-03 (Rendu): #24 crash on 0.3.2 (Intel HD 520, 2 cores, native): event Set on a reused kernel object
Crash 0xC0000005 reading 0xFFFFFFFFFFFFFFFF in rexruntime.dll+0x2AE5EB, symbolized with the PDB of the shipped DLL (same SHA-256): `rex::system::XEvent::Set` (xevent.cpp:77) <- `xeKeSetEvent` (xboxkrnl_threading.cpp:472), on the game thread that opens the sound banks, just before the match. The guest frames under it are stack-scan guesses. Not rendering: not the render thread, not the 512x512 resolve loop (a per-frame UI target seen in every log), not the PSO compiles (last one 55 s earlier). Cause: for a guest KEVENT, `XObject::GetNativeObject` keeps a handle inside the guest struct and the template `GetNativeObject<T>` reinterpret_cast the object it finds to T without checking its type; a struct whose memory was reused for another kernel object (or whose handle is gone) was then read as an XEvent -> garbage `event_` pointer. A race, so seen on 2 cores. SDK patch `rexglue-sdk-native-object-type-check.patch`: the template checks `type() == T::kObjectType`; on a mismatch an event / semaphore / mutant is re-created from the guest struct, other types return null (callers already return 0); a stale handle (lookup fails) re-creates it too. Log: "GetNativeObject: ... re-creating it". Not reproduced here (no 2-core race); built with build.ps1 -Sdk, game run not done yet (waiting for the PC).

## 2026-11-03 (Perf) Auto fallback of 60 fps scenes on slow PCs (cvar wwe2k15_60fps_auto, default true; threshold wwe2k15_60fps_auto_ms = 26)
Players' logs (#28 GTX 940MX + i7-7500U, #27 Radeon 610M, #24 Intel HD 520): "gpu wait" is 0, the render thread's "work" is 18-32 ms per frame, i.e. CPU-bound
(an entrance at 31.7 ms/frame fits the console's 30 fps but not 60: the game logic follows the frame rate, so the scene plays in slow motion).
`framerate_hook.cpp`: while a scene runs at 60 instead of 30, if the average frame time stays above the threshold for two windows of 90 frames, the game's own
"drop to 30" (`sub_82AB1668`) is run from a saved register copy and scenes stay at 30 for the rest of the session ("[fps] scene cannot hold 60 fps").
Test (native, this PC, threshold lowered to 14 ms to force it): triggers 3 s into the first scene, the scene then runs at 30.0 fps and lasts 80.9 s (same as at 60: logic speed
unchanged), the next scene starts at 30 too, "back to 60" after each, no crash. With the default 26 ms and 1 core (affinity) this PC still holds 60 in scenes (no trigger).
Pipelines (#24, 6 fps in the first match load): `pipelines.bin` (pso_recorder) already persists and replays them; only the very first match of an install stalls
(45-120 ms per pipeline on Intel); not changed.

## 2026-11-03 (Perf) Fatal 4-way on 2 cores, native (profile for #27 Radeon 610M / #28 / #24)
Fatal 4-Way (4 wrestlers in the ring), this PC limited to 2 logical cores (affinity 0x3, set after start), 60 fps scenes on:
- Entrances (4 in a row, 70-100 s each): 60.0 fps, work 8.6-9.7 ms/frame, 128 % of one core (render thread 42 %, game logic 27 %, GPU Commands 20 %).
- Match: 60.0 fps (max gap 18-20 ms), work 8-9 ms, 105 % of one core (render thread 29 %, 17.7 %, 15.4 %, 14 %): no stutter. #27's stutters are not reproducible here:
  their CPU is several times slower, so the same work (about 1 core here) does not fit.
- RIP samples (4 busiest threads, 40 s): 81 % ntdll waits; of the 10 % in game code, the largest native items are `UploadPixelShaderConstants` 7 %, `UploadVertexShaderConstants` 3.6 %,
  `UploadSharedConstants` 2.9 % (constants about 13 % of the game-code samples), `XXH3_64bits` 3.6 % (texture/geometry change hashing), `FlushRenderStateLocked` 1.4 %;
  the rest is a flat spread of recompiled game functions (none above 3.6 %). So a CPU-bound PC cannot be fixed by one hot function; at best a few %
  from the constants upload (already deduplicated: "constant blocks uploaded/reused" in the [perf] cpu line).
- The re:Blue render-thread split line ("draws / constants / textures / geometry") exists only in Android builds (`present.cpp`).

## (Mods) Camera cuts gate (#19, #32): static search, not found (2026-11-04)

Analysis only, game not launched, no code changed.
- Nothing in the repo, in WWE '12's docs/CLAUDE.md or in Jarrod's changelog mentions a camera-cut option or its gate.
- The generated C++ has no strings (only `sub_8xxxxxxx`), `default.xex` is still packed and the localisation text
  (`string.pac`, `string_pf.pac`) is scrambled (no readable ASCII/UTF-16), so the option cannot be located by name.
  Decoded pacs (all 337) contain no "camera cut" text; `com.pac` "Cut*" names (CSCut, FallCut, SelectCut...) are
  AI/motion state names, not camera settings; `pac\cab` is arena models, not cameras.
- Therefore the gate has to be found dynamically (see the test plan sent to Main): toggle the option in the Options
  menu and diff the options struct in guest memory, then put a read trap on the flag (`memtrap.cpp` pattern) and take the
  reader's caller with `stackscan.ps1`; compare against a grapple/finisher where players say it is ignored.

## 2026-11-04 (Perf) "Steam Deck" stand-in profile and small-PC numbers (native; muted, windowed on screen 2)
Stand-in = this PC's AMD Radeon iGPU (`--svr_gpu_device`), window 1280x800, `--svr_render_scale=720`, affinity 0xFF (8 logical processors), `--audio_mute=true --fullscreen=false --monitor=2`:
| case | fps | worst gap | CPU | memory |
|---|---|---|---|---|
| 1v1 demo | 60.0 | 18 ms | 72 % of a core | WS 1.13 GB, private 1.71 GB |
| Chamber 6-man | 59.5-59.8 | 32-38 ms | 111 % | peak WS 1.40 GB, private 1.65 GB |
| 1v1 entrances (60 fps on) | 58-60, scenes 81 s | | | peak WS 1.25 GB, private 1.53 GB |
Work per frame 6-8 ms of 16.7, GPU wait 0 (the iGPU is not the limit at 720p). The Deck's GPU (RDNA2, 8 CU) is stronger than this iGPU; its CPU is the unknown.
First launch on 2 cores (affinity 0x3, empty cache): "609 / 609 done" is 2 s with 1 or 2 shader threads (4 draw waits, 70-80 ms in all); the 16 s seen earlier is how long the game takes to
create its shaders on a throttled CPU, not conversion time. Memory fits a 4 GB machine (peak private 1.8 GB).
Wine/Proton code review and run guide: `docs/LINUX_STEAM_DECK.md` (untested on Linux: no machine). `port/tools/dev/memlog.ps1` samples WS/private memory.
Note: the Windows focus rule applies in windowed mode too: `nav.ps1` sends nothing when another window is active (first deck entrance run aborted that way).

### Update 2026-11-04 (evening): camera cuts option located (Mods, #19 / #32)

Found with `memdump`/`memdiff` and `memtrap` (game muted, windowed, monitor 2, closed afterwards; option left ON).
- The option is in the pause menu: PAUSED -> VISUAL PRESENTATION -> CAMERA CUTS (ON/OFF dialog; the highlighted line is the
  current value). Keys: the arrow keys do not move the cursor with nav.ps1 (no extended-key flag); use S / Z (stick) for
  down / up, SPACE = A, ENTER = pause and "back one level".
- Flag = **one byte at guest 0x836FECE4** (1 = ON, 0 = OFF; toggled three times, only this byte differs from the noise). The
  game object holding it is returned by `sub_827409F0` (options/settings singleton): flag = `lbz rX,15204(r3)` (+0x3B64).
- Readers seen at run time (TU4): `sub_824BB6F0` (predicate: flag 0 -> returns 0, else tail to `sub_824BB130`, which holds the
  real "may the camera cut now?" logic with move/state tests, `sub_824C28C8`, option bytes +14/+41/+60/+6 and a loop over the
  wrestlers); `sub_8244DB60` (copies the flag into object+644, a camera object); `sub_824BB870` (large camera function, uses
  flag == 1). `sub_824BB6F0` has 9 callers (recomp.1/103/119/129/205/276/288/299). Host ASLR: image base is not 0x140000000 in
  memtrap output; use rip - "image base" line + 0x140000000 for llvm-symbolizer.
- The grapple/finisher exclusion (if it exists) is therefore in `sub_824BB130` or the callers, not in the flag itself; the flag
  read is not what blocks them (forcing it to 1 changes nothing if it is already 1).

### Update 2026-11-04 (late): static reading of sub_824BB130 (camera "may cut now?" predicate) (Mods)

`sub_824BB130(this)` returns 1 = a camera cut is allowed, 0 = not. `this` = the wrestler/actor whose move is playing
(`*(this+28)` -> u16 current move id at +0). Order of the tests (TU4 addresses, `port/generated/default/wwe2k15_recomp.323.cpp`):
1. move id 56194 + a linked actor (+836 / +2712) whose virtual +128 says no -> 0; global at 0x83xx3F70 (`lis -31896` +16240) == 2 or 4
   -> 0 (game-mode values); `this+70` and `sub_824C28C8(moveid)` -> 0; options byte +14 -> 0.
2. count of active wrestlers (up to 7, table at 0x82xx3F00): per-actor state `+3752` in {1,4,6,2}; several early-outs with
   options bytes +41/+6/+60 (+60 and move id 1386 -> return 1), `sub_824CEB70`, `sub_824C3DE0` (move id in [11500, 11600)).
3. loop over the other wrestlers (checks `sub_824C7B18`, `sub_824C1B60`, `sub_824CBF20`, `sub_824C3B10`, `sub_824CFCB8`, ...): any
   hit -> keep going, a final miss -> 0.
4. **Tail (0x824BB53C-0x824BB6E4)**: `sub_82340660(this+1872)` (= [this+1876] != 0) -> return 1. Otherwise the current move id is
   compared against `sub_824DB0F8(this, k)` for k in {112,113,114,115, 91,92,93,94, 98,99,100,101, 105,106,107,108}; any equal
   -> return 0 (NO cut). `sub_824DB0F8(this,k)` = u16 at `moveset_ptr + (k+222)*2` (moveset ptr = `sub_82452B30(this)`): these
   are 4 groups of 4 move slots (each group = 7 slots apart), i.e. almost certainly the signature/finisher (and their ground/
   variant) slots. This is the finisher/signature exclusion players describe. 16 call sites, LR 0x824BB570..0x824BB6xx.
- The grapple (non-finisher) case is not confirmed: nothing else in the function is keyed on a move-id list except 56194, 1386,
  [11500,11600). If grapples are also locked it is either one of those, an earlier early-out, or data (camera tables).
- SvR 2010's generated code has no function with the same slot list (searched), so no like-for-like comparison is possible.

**Smallest patch (not written, waiting for Main)**: a hook `extern "C" REX_FUNC(sub_824DB0F8)` (framerate_hook.cpp pattern) behind
a cvar (e.g. `wwe2k15_camera_cuts_on_finishers`, default false until tested) that, when `ctx.lr` is in 0x824BB570..0x824BB6E4,
sets `ctx.r3.u64 = 0xFFFF` (never equal to a move id) and returns without calling the original; all other callers pass through.
Only the 16 finisher/signature compares are neutralised; the rest of the predicate and the option flag stay as they are.
Test plan: pause menu camera cuts ON, do a finisher and a signature in 1v1 with the cvar on/off (cut or no cut), then a
normal grapple, an entrance/replay and a 6-man for crashes; log (once) the move id and k when the hook fires.

### Update 2026-11-04 (night): camera cut predicate measured in a running match (Mods)

Diagnostic build (cvars `wwe2k15_camera_cuts_diag`, `wwe2k15_camera_cuts_on_finishers`, not committed; logs kept in work\dev\camcut_off.log
/ camcut_on.log, ignored by Git), 1P mashing keys against the AI, option CAMERA CUTS = ON. Answers of `sub_824BB130` by move id
(first occurrence of each id/answer, ~80 lines per run):
- Moves of the actor are the ids in the slot table: signature/finisher ids are in the 50000-51400 range (examples of one wrestler's slots:
  112-115 = 51091 51058 51091 51058, 91-94 = 50206 50389 50206 50298, 98-101 = 50531 50052 50464 50463, 105-108 = 50442 50034 50389 50034).
- **Confirmed**: with the cvar off the slot test refuses (answer 0, reason "REFUSED in the slot test") 50463 (slot 101), 50464 (slot 100),
  50052 (slot 99), 50531 (slot 98): moves of the 98-101 group (4 hits in about 10 minutes of play).
- Most other 5xxxx moves (50034, 50140, 50206, 50393, 51036, 51052, 51329...) and the plain ids 100-104, 800-810, 10280, 40116... are refused
  by an earlier test ("other early test", about 20 distinct ids per run), so the slot test is not the only gate; the early tests
  depend on state (the same id 50463 was refused early in one run and in the slot test in another).
- Two answers 0 came from the end of the opponent loop (`sub_824CC060` on the opponent's move: opponent 29002 / 20600 while the actor played 210 / 218).
- Moves answered 1 (cut): about 40-57 distinct ids per run (ids < 500, 10xxx, 29xxx, 38xxx-40xxx), never a 50xxx id.
- The "cut allowed by the cvar" case was not reached in the cvar-on run (no slot-test hit in 5 minutes), so the effect of
  `wwe2k15_camera_cuts_on_finishers` is not yet seen on screen. Neither build crashed; 60 fps throughout.

### Update 2026-11-05: the early gate is "actor and partner both in a hold" (Mods)

Diagnostic run with state dump (work\dev\camcut_early.log / camcut_early2.log, not in Git). Every move refused before the slot test and the
end of the opponent loop had: settings bytes +41/+6 = 0, `sub_824C28C8` = 0, `sub_824C3DE0` = 0, actor state +3752 = 0, 3 actors / 2 active,
so none of the counting tests fired. What they all had in common was a linked partner (`actor+836` != 0) and `vfunc[128]` of both actor
and partner = `sub_824AE850` (TU4). `sub_824AE850(x)` = x's "is in a hold" answer: virtual 144 true, then 1 if state +3752 is 4/6,
otherwise the hold flag `[holdobj+100]`. In `sub_824BB130` (0x824BB1D0-0x824BB21C): "actor in a hold AND partner in a hold -> no cut"
(call sites: actor `lr 0x824BB1EC`, partner `lr 0x824BB214`). Grapples (ids 100-104, 800-810, ...) and grapple finishers (50xxx) are all in that state,
which explains players seeing no cuts on grapples and finishers; the 16-slot test is only reached by a move whose actor is not flagged "in a hold".
Smallest patch candidate: answer 0 from `sub_824AE850` when called with `lr == 0x824BB214` (partner check) so that test E can never refuse;
the slot test stays handled by `wwe2k15_camera_cuts_on_finishers`. Not tried in game.

## 2026-11-05 (Perf) [load] line now reports file reads and CPU (SDK patch rexglue-sdk-iostats.patch)
`[load] 1.0 s: read X MB in N calls (T ms) | textures ... | pipelines ... | cpu C ms | F fps`: NtReadFile totals (same counters as WWE '12 PC) and the process's CPU time per second.
First reading, Chamber 6-man load on this PC (SSD, warm caches): reads are tiny and slow-paced: 0.1-3.5 MB/s, 1-43 calls/s (about 15 MB for the whole 12 s load), read time 0-4 ms/s,
process CPU only 78-250 ms per second, 60 fps. So the load is neither disk-bound nor CPU-bound here: the game waits between small reads (one step per frame group), which is the lever
still to find. Players' logs will now show whether a slow load has long read times (HDD) or low CPU (waiting). NOTE: "textures N" in [load] = texture mirrors rebuilt when a draw binds a
changed texture, i.e. mostly the loading screen's own animated textures (~120/s), not loader work.

## 2026-11-05 (Perf) What paces the load: the I/O threads are idle, requests come from the game's frame-driven scheduler (stopped: no small hook)
Dev probes (kept outside Git in `work/dev/exp_ioprobe/`: a log of every NtReadFile with host thread id + path, per-thread wait/sleep probe, stack scan with thread names), Chamber 6-man load (~12 s):
- Reads come from 3-4 threads: the pac loader (`XThread ... F8000720`, entry `sub_82B99770`, reads `pac\ch\*.pac`, `mot*.pac`, `menu*.pac` in 128 KB blocks), the job helper (the one `job_dispatch_fix.cpp` serves,
  `sub_8261E8B8` loop; it also reads big `mot*.pac` chunks: 11-29 MB each), Wwise `AK::IOThread` (`sound\*.pck`) and the Bink IO threads (`movies\wwe15logo_title.bk2`).
- Reads happen in bursts in the first ~6 s (30-95 calls/s), then nothing for the last ~5 s of the load: the end of the load waits on something else.
- The pac loader thread sits in a request-queue pop (`sub_82B9C5B8`: NtWaitForSingleObjectEx on a semaphore at this+40); the producer `sub_82B9C4D0` (push) only sleeps (KeDelayExecutionThread) when the queue is full.
  So the loader is not paced by a timer, Sleep or vblank of its own: its requests arrive from the game's frame-driven resource code above (`sub_82B9D6D0`, `sub_82B9DBA0`, `sub_82B9DE28`/`DED8`,
  a layer of file API wrappers used from many places). No single "N per frame" budget variable was found; the nearest equivalent of WWE '12's loader budget is not reachable with a small hook.
- Per-frame waits seen: 5 game threads at the frame barrier `sub_82B36418`, the job helper at `sub_82B2A240`; none of them is the loader.
Conclusion: STOP here (time box of the task). Ideas not tried: trace the callers of `sub_82B9D6D0`/`DBA0`/`DE28` with the guest-stack walk (backchain `[r1]`, saved LR at `[prev-8]`) from the NtReadFile entry
to find which game code issues the requests and how many per frame.

## 2026-11-04 (Launcher): Steam Deck / Proton audit of the launcher
Code review only (no Linux machine here); the launcher and updater changes build and were checked on Windows.
- **Gamepad navigation**: `NavEnableGamepad` was already on and SDL3 feeds D-pad / A / B / LB / RB. Missing: the left stick
  (added: mapped to the ImGui LStick keys), a visible focus (the angled tiles are invisible buttons, so ImGui drew nothing: tiles
  now get a gold outline when focused) and activation of a focused tile by A / Enter (a tile only reacted to the mouse). The JOUER
  tile is the default focus. Needs a Steam Input *gamepad* layout for the non-Steam shortcut (the desktop layout turns the pad into a mouse).
- **Detection**: `RunningUnderWine()` (ntdll exports `wine_get_version`) and `OnSteamDeck()` (env `SteamDeck=1`, set by Steam in game
  mode). Under Wine the window starts at 0,0 maximised (it used to open at 100,100 and overflow a 1280x800 screen). On a Deck with no
  saved options (first start) the defaults are: native renderer, 720p internal, full screen, vsync, 60 fps entrances, CPU yield, keyboard off.
  Saved options are never touched.
- **What may break under Wine, and what was hardened**:
  - Fonts: `C:/Windows/Fonts/bahnschrift|segoeui|impact.ttf` do not exist in a Proton prefix, so the UI used ImGui's tiny default font.
    Now `GetWindowsDirectory()` + a chain (bahnschrift, segoeui, arial, tahoma, verdana, calibri; impact, arialbd, tahomabd, verdanab).
  - Starting the game: `ShellExecuteExW` may fail or return no process handle on unix-style paths: under Wine it falls back to `CreateProcessW`.
  - Updater: `WinHttpOpen(AUTOMATIC_PROXY)` can be refused: falls back to DEFAULT_PROXY then NO_PROXY. TLS goes through Wine's winhttp
    (gnutls); if certificates fail the update check just reports "failed" in ABOUT (nothing else depends on it).
  - Left alone because they are fine under Wine/DXVK: D3D11 device (DXVK; the WARP fallback does not exist, the launcher then says it cannot
    start its UI), `DwmSetWindowAttribute` (stub), `IFileDialog` (Wine implements it; paths come back as `Z:\home\...`), `SHGetFolderPath`,
    DXGI adapter names for the native GPU choice (DXVK reports the Vulkan names).
  - Not testable here: `JOURNAUX` / `OUVRIR LE RAPPORT` use `ShellExecuteW("open")` on a folder / .txt (Wine hands it to xdg-open: may do nothing on a Deck).

## 2026-11-05 (Perf) The last ~5 s of the Chamber load: idle, not the port's work
RIP samples of the 30 busiest threads over PLAY+6 s .. PLAY+12 s (`chamber.sh` with `LOADPROF=samp SDELAY=6 SSEC=6 STOP=30`): 4 cores 98.4 % in ntdll waits, 1.3 % game code
(of which UploadPixel/VertexShaderConstants, texture mirrors: the loading screen's own frames); 2 cores 96.9 % waits, 1.9 % game; 4 cores with `pipelines.bin` removed (pipelines rebuilt) 93.9 % waits,
2.1 % game, 3.4 % win32u. No pipeline/shader/upload work in that window, no GPU wait. The [load] lines (2-core run) show the shape of a load: reads of 14-35 MB/s in exactly ~30 calls per second
(one request every 2 frames, same on every machine) for several seconds, then no reads and 1 core of CPU once the match runs. So the port does nothing slow there; the tail is the game waiting.
Lead not followed (time box): the 30 calls/s cadence looks like one job per 2 frames from the job dispatcher (`sub_8261E230` hook in `job_dispatch_fix.cpp`, 6 call sites); making it
dispatch more often during loading would shorten the read phase (about 6 s here), but the call sites/semantics are unknown. `chamber.sh` samp mode now takes SDELAY/SSEC/STOP.

## (Mods) Custom logo import (#21, #29): study (2026-11-05)

Analysis only, no game run, no code.

**How WWE 2K14 recomp (Jarrod / promethendev) does it** (read from its public source, `src/logo_import.h`, `src/launcher/logo_save.h`, and its CHANGELOG):
- Mods -> Logos in the launcher. A PNG is handed to the game by cvar (`wwe2k14_logo_import`, `..._file`, default `mods/logos/import.png`); the
  launcher never decodes it. The game hooks one function (`sub_833A8730`, "editor image -> canvas") while Create-a-Logo is open, resizes the PNG
  (WIC, exact 256x256 or 128x128, no aspect ratio kept) and writes ARGB big-endian words into the editor's three image copies
  (`P+96`, `P+0x40068`, `P+0x80070`, 8-byte header then w*h words), then sets the update flag (`P+92`).
- The launcher then drives the game with an input script (state asserts on game memory at each screen, quits without saving on any mismatch) to
  press ACCEPT so that the GAME writes its own save. It backs up the save folder first (10 backups kept), fills the next free slot (20 slots
  per page layout) and re-reads the save to verify. 2K14 save facts: `545408B2\00000001\00PaintTool.pt\SaveData.Dat`, 4 `ZLIB` blocks, 20 slots of
  0x50468 bytes (used flag, w, h at +0x40/+0x44, ARGB pixels at +0x48). No checksum handled by the importer: the game writes the save.

**What 2K15 has (from our own files):**
- No `PaintTool` string anywhere in the decoded pacs; the save is one `SaveData.Dat` (not a separate paint-tool file); the stats table in
  `menu.pac` has `BASIC_CREATE_{SUPERSTAR_CAS,DIVA_CAS,ENTRANCE,FINISHER,STORY,ARENA,CHAMPIONSHIP}_COUNT` and `BASIC_EDIT_SUPERSTAR_THREADS_COUNT`
  but no create-logo counter. So a standalone Create-a-Logo may not exist in 2K15: not confirmed (needs a look at CREATIONS in game).
- Logo-related pieces that do exist: `edit.pac` shader samplers `g_mSampLogo0/1` and `CapLogo` (logo layers of the attire compositor used by Superstar
  Threads), `CAALogo` in `_startup.pac` / `cab\CAB.pac` (Create-an-Arena logo parameter), stock logo meshes in `car/*`, `parts_*`.
- The user's current save is nearly empty (17 non-zero 4 KB pages, one ZLIB block of 1.89 MB inflated); it cannot be used to read the logo layout.

**What mods\ does today** (docs/MODS.md): replaces whole files by relative path (pac, movies, sound, TU files) read-only, GAME: and UPDATE:, mods win over game_update.
It has no logo-specific feature; replacing a stock logo means replacing a whole .pac (tens of MB) and a repacker.

**Feasibility (preliminary):**
1. Static replacement of stock logos (arena/ring/attire textures) by mods\pac\...: needs a pac repacker/texture injector (WWE '12's `svrfmt` pac/archive/texture
   code is a model; licence: Kaiko's code, ideas only). Unknown: whether the game accepts a repacked, uncompressed EPK8 (menu.pac is an uncompressed EPAC and works).
   Effort: days to a week. Risk: medium (format details, XCTD queries).
2. 2K14-style live import: only if 2K15 has an editor with a PNG-sized canvas. Needs: confirm the menu, find the editor's image-to-canvas function (read trap /
   memdiff as done for camera cuts, ~1 day), a hook like `logo_import.h`, plus a save-writing path (input script) and backups. Effort: 1-2 weeks. Risk: medium-high.
3. Smallest prototype after confirmation: a cvar + hook that overwrites the editor canvas from `mods\logos\import.png` while the editor is open (no UI automation), user presses ACCEPT.
Needed from the player: PNG (square, 256x256 or 128x128 if it matches), a save backup (we make it), and for step 1 a look at CREATIONS to say which editor holds logos.

## 2026-11-05 (Perf) "Light mode" for slow CPUs: no lever found in the draw calls
Slow-CPU stand-ins (`port/tools/dev/jobcap.ps1`: Windows job-object hard CPU cap on the game process; affinity masks): with 1 logical core uncapped, the Fatal 4-Way match still holds 60 fps (75 % of a
core) but the 60 fps entrances exceed the limit (29.7 ms per frame) and the automatic fallback to 30 fps triggers (as intended, #28). Capped at 0.35-0.5 of a core the Chamber falls to 30-46 fps with
frame gaps of 170-350 ms (artefact of the cap's 300 ms periods, so fps is noisy; use CPU totals instead).
Equal-footing CPU test (Chamber, 4 cores, 30 s `thread_cpu` total, noise about +-10 %): base 93 % and 103 % of one core; `--wwe12_shadows=false` (skips draws into R32_FLOAT targets with depth) 106 %;
`--svr_skip_shaders` (new dev cvar: draws using the listed vertex/pixel shader hashes are skipped) on the three biggest draw groups of a match frame (63EC47B29CD9DB33: 144 draws into the main target,
BDFF9625124636EE: 121 draws into 512x256, C35DF1151DFFDA5A: 91 draws into 512x512) 98 %, 97 %, 102 %. None is measurably cheaper than the base: skipping up to ~30 % of a frame's draws does not
reduce the CPU, so the render thread's draw submission is not what makes slow CPUs struggle; the CPU goes to the game's recompiled code (flat profile, see 2026-11-03 notes).
Conclusion: no safe "light" setting from skipping passes; the remaining CPU lever on slow PCs is the automatic 60 -> 30 fps fallback of scenes (already in). Dev tools kept: `fatal4.sh`, `jobcap.ps1`, `svr_skip_shaders`.

### Update 2026-11-05: Create-a-Logo EXISTS in 2K15 and is the same design as 2K14 (Mods)

Checked in game (muted, windowed, monitor 2, closed afterwards; save backed up to work\dev\save_backup_before_logo and found identical afterwards).
- Path: main menu -> CREATIONS (4th entry down from PLAY) -> submenu SUPERSTAR / SUPERSTAR THREADS / ENTRANCE / MOVE-SET / ARENA / CHAMPIONSHIP / **LOGO**.
- First entry: "In order to use custom logo, a Custom Logo save data must first be created. Would you like to create one now?" (YES / NO; NO ->
  "You can't start custom logo without creating the save data...", back to the menu). Same flow as 2K14's `00PaintTool.pt`.
- Then the LOGOS grid: 2 pages x 10 slots (1/2), slot 1 holds a default 256x256 "YES!" logo (as in 2K14), the others EMPTY; Y = COPY/PASTE, X = DELETE.
- Opening an empty slot: SELECT CANVAS SIZE = 128x128 or 256x256 pixels, then the editor (TOOLS: pen, shape, line, eraser, rotate, flip, fill...; checkerboard canvas).
- No file was written by merely opening it (the logo save is only written on ACCEPT), the user's SaveData.Dat is untouched.
- Input quirks: arrow keys do not reach the menus; stick keys do (S down, Z up, A left, D right). The YES/NO dialog only answers to the D-pad: launch with
  `--keybind_dpad_left=L --keybind_dpad_right=J` and send L/J. The first ENTER after launch is lost (send it twice); the main menu needs ~35 s after START.
Consequence: the 2K14 recipe (hook the editor's image->canvas function, ARGB big-endian words, script ACCEPT, game writes its own save) applies; what is missing is the 2K15 address
of that function and the editor object layout (find with memdump/memdiff on a blank vs a drawn canvas, then a read trap on the canvas page).

### Update 2026-11-05 (later): the Create-a-Logo editor image function found in 2K15 TU4 (Mods)

Method (game muted, windowed, monitor 2, closed afterwards, save untouched): in the 256x256 editor draw a black line (200 pixels), scan guest memory for runs of
`FF000000` words (work\dev scratch script `runs.py`): the editor image copies sit at 0xA4F6C51C+/0xA4FAC524 (spacing 0x40008 = P+96 vs P+0x40068), more
copies elsewhere (undo/canvas). Write/read trap (memtrap with a deeper stack walk) on those pages, then llvm-symbolizer on the return addresses.
- **`sub_83277F00(P)` (TU4) is the editor's "image -> canvas" update** (the 2K14 recomp's `sub_833A8730` equivalent): reads the update flag `[P+92]`, the canvas
  `O = [P+16]`, uses the image at `P+96` (8-byte header + w*h ARGB words) and the backup copies at `P+0x40068` and `P+0x80070` (chosen by flags `[P+24]`/`[P+28]`),
  copies them to the canvas buffers with memcpy (`sub_82B2A180`, 0x10000 words for a 256 canvas, 0x4000 for 128; `sub_831F6848(O)` returns the width).
  Callers: `sub_83278CC8(P)` (`[P+20]` state 1 -> sub_83277F00; state 2 counts `[P+32]` down) <- `sub_829AAF20`.
  Identical layout to Jarrod's 2K14 notes (P+92 flag, P+96 image, P+0x40068, P+0x80070, O = [P+16]).
- Canvas size menu: first entry 128x128, second 256x256; the editor opened on an empty slot for 256x256 shows X/Y coordinates 0..255.
- Prototype plan (not written): hook `sub_83277F00` (REX_FUNC + `__imp__`), when `wwe2k15_logo_import` is on and the file `mods\logos\import.png` changed, decode it
  (WIC), resize to the canvas size read from the canvas object, write ARGB big-endian words into the three image buffers (after the 8-byte header), set `[P+92]=1`, call the original.
  Then ACCEPT in the editor saves it as a real logo (the game writes its own save). A launcher button + input script can come later.

### Update 2026-11-05 (evening): logo import prototype tested (Mods)

`port/src/logo_import.cpp` (cvar `wwe2k15_logo_import`, default false; hook `sub_83277F00`; PNG `mods\logos\import.png`) built and tested in game (muted, windowed, monitor 2):
- 512x512 PNG with transparency imported on a 256x256 canvas: colours and alpha correct (screenshots li_6c.png, li_10c.png in work\dev), ACCEPT -> the logo shows in slot 2 of the
  LOGOS grid; after killing and restarting the game it is still there (persisted by the game's own save, no write by the hook).
- 100x60 PNG on a 128x128 canvas: imported (stretched to the square, aspect ratio not kept, as in Jarrod's 2K14 importer; a "fit with transparent margins" option is possible later).
- A text file renamed import.png: one WARN line ("not a readable image"), empty editor, no crash. Missing file: nothing happens.
- Logs: "logo import: ... loaded (512x512)" and "picture written into the editor (256x256 canvas, editor A4F5E7D0)".
Facts learned:
- **The real save folder on this PC is `C:\Users\Melvin\Documents\WWE2K15\B13EBABEBABEBABE\545408B6\`** (not %LOCALAPPDATA%\WWE2K15: the older runs used that one). Logos are
  `00000001\00PaintTool.pt\SaveData.Dat` (53,834 bytes with the default logo + one import) and `Headers\00000001\00PaintTool.pt.header`, same name as 2K14. The main save is `SaveData.dat\SaveData.Dat`.
  My first backup copied the wrong folder; the logo files created by the tests were copied to work\dev\logo_save_made_by_tests and removed (the first test, 16:41, had created them: the game then
  asks "Custom Logo save data must first be created" again, as at the start).
- Input quirks (mnk defaults): X button = L (so L on the logo grid opens "delete this logo?", answer NO), Y = P, LT = Q or I (I worked, Q did not), RB/LB = 3/1, D-pad = Shift+arrows, B = Backspace.
  ACCEPT in the editor: LT (I) to the tools window, stick down x3 (pen -> eraser -> fill -> ACCEPT), A.
Not done: automatic ACCEPT/launcher button, aspect-ratio-preserving import, 2K14-style slot picker; nothing is exposed to players.

## 2026-11-09 (Rendu) Created superstar portrait (#34), arena thumbnail (#35), championship freeze (#33)
Reproduced on this PC (native, RTX 5070 Ti, internal 2560x1440 = 2x), the user at the pad.
- **#34 cause:** the created superstar's portrait (target 736x1280, 11 mips, k_8_8_8_8) is drawn with predicated tiling:
  4 stacked 768x320 tiles, drawn once when the superstar is saved (ACCEPT); the CPU compresses it in that same frame.
  Native learns a tiled surface's full extent only during its first frame (SvrNoteTiledResolve), too late for a picture
  drawn once: only the top tile (the head) existed, the rest of the saved portrait was old memory, i.e. noise on the
  selection screen. Also: targets resolved from a surface above 1x were never read back (`extent > 4`),
  WriteGuestTextureBase refused packed-mip textures, and mipmapped targets were only read back 2 frames later.
- **#34 fix (confirmed on screen by the user):** 768x320 surfaces start at the 768x1280 extent (like 320x736/640x736);
  one-off resolves of 16:9 or scaled targets are read back (downscaled with an area filter to the texture's size),
  immediately when the target has mips; packed-mip bases (both sides > 16) are written.
- **#35 cause/fix (confirmed on screen):** saving an arena takes a 1280x720 shot into a target made for it and the CPU
  reads it at once; one-off resolves into a target created in that same frame are now read back immediately.
  Side cost: scene targets read back once at scene starts (37 read-backs in a whole title -> entrance -> match run).
- Kept: cube targets are never read back (WriteGuestTextureBase cannot write them). Deferred read-backs are dropped if
  the texture header changed since the resolve (memory reused).
- Debug: `--svr_log_readbacks=true` logs each read-back (memory range written), the first resolve of each burst and
  the one-off decisions; `--svr_dump_readbacks=true` also dumps targets 1024 px tall and the raw guest memory.
- Regression (native 1v1 with entrance, title -> match): 0 critical, 56-60 fps per 5 s, one 345 ms gap at match load
  (wrestler load, not a read-back of this change). Superstar Threads: the user edited Adam Rose's attire and played him vs CM Punk at 720p:
  attire normal on screen, its 2048x1024 composite read back (9x, written: true). The attire targets are never 16:9 nor
  scaled, so the render scale does not change their path; the Xenos exe (wwe2k15.exe) shares none of this code (the SDK
  patch only adds a log line on a bad packet).
- **#33 (not fixed):** the freeze reproduces (Create a Championship, moving logos). New SDK log
  (`rexglue-sdk-bad-indirect-buffer-log.patch`): the bad indirect buffers start with floats (3ACCCCCD 3B360B61 0 0
  3F800000 = 1/640, 1/360, 0, 0, 1.0: shader constants), at a different address each time. So the game's INDIRECT_BUFFER
  points at a constant block; it is not a native write-back over a command buffer. Next: log the primary-ring
  INDIRECT_BUFFER packet and the guest caller that emitted it.

## 2026-11-09 (Rendu) Create a Championship freeze (#33): two threads in the D3D ring
- **Cause:** the game's main thread runs the D3D helper sub_82BA8358 (called from 82BA2600, once per texture while a
  logo list loads) and it writes packets (WAIT_REG_MEM, rect-list draws with ALU constants) into the same D3D command
  ring as the render thread, with no lock. A segment was then closed in the middle of the other thread's packet
  (a type-0 header 001F4000 cut after 8 of its 32 dwords). The SDK command processor drops the rest of that indirect
  buffer (its fences) and the next one starts with floats. The game then waits on its fence forever.
- Proved with a probe (helper on the main thread while the render thread is in the ring wait sub_82BB0180), and
  reproduced with keys: Create a Championship > Logos, switching categories/logos (`work\dev\logo_loop2.sh`).
  The race also exists in wwe2k15.exe (Xenos); there it did not freeze in 15 rounds.
- **Fix (cvar `wwe2k15_d3d_ring_lock`, OFF by default for now), render_wait_hook.cpp:**
  - a handshake: the render thread "parks" only inside its ring wait, its fence wait (sub_82BAFB78) and at a
    present when a helper is waiting;
  - helper calls run only while it is parked, one at a time;
  - bounded waits (helper 50 ms, park 100 ms), then each side goes on as before, logged. No deadlock possible.
  - A first version where the render thread held a timed mutex dropped boot to 20 fps (helper timeouts): dropped.
- Results with the lock ON:
  - logo loop: native 20 rounds, Xenos 15 rounds, no freeze, 0 bad indirect buffer;
  - about 9,000 helper calls per session, 2 "alone" (the first 2, before the first present), 0 park timeouts;
  - 1v1 with entrance: native 59-60 fps; Xenos same 30 fps windows as with the lock OFF (20 vs 24 of 79).
- **ON by default since 0.3.5** (to turn it off: `wwe2k15_d3d_ring_lock = false` in wwe2k15.toml), after: a Superstar
  Threads attire match by the user (attire normal), 7 Elimination Chamber loads in a row (59.7-60 fps, max gap 31-50 ms,
  0 critical, 0 park timeouts; `work\dev\chlock1..7.log`).
- SDK patch `rexglue-sdk-bad-indirect-buffer-log.patch`: on a bad packet, logs the indirect buffer's dwords and the
  packets of the buffer that called it.
- **For Perf:** a stall of 1.3 to 7.7 s about 10 s after launch, before the title screen, with or without the lock
  (native, 2026-11-09 runs `work\dev\lockon*.log`/`lockoff.log`; earlier runs that day had none). Its length varies
  from run to run.

### Update 2026-11-09: in-game settings menu, SHOP -> EXIT abandoned (Mods)

- **F10 menu** (`settings_menu.h`, commit 5f01799): ImGui window (keyboard + XInput pad, Back+Start 0.4 s), writes only changed keys to `wwe2k15.toml` and `launcher-options.ini`;
  tested with the normal and the native renderer. A **Quit game** button (Yes/No confirmation) closes the game by posting WM_CLOSE to the process windows
  (`quit_game.h`); `RequestDeferredQuit()` from the menu callback left the process hung, WM_CLOSE exits in 1 s.
- **SHOP -> EXIT in the main menu: not done.** Relabelling the SHOP string (id 59170, 5 languages, icon U+E018 around the word; "Xbox Live" is a greyed image, no text) works, but the
  main menu's "A" handler was not found: `sub_8276C030` (error box 29004/29900), `sub_827A8C00` (SmartMenu network state, message 29803 when `sub_82724210()==1`) are NOT
  run when SHOP is chosen; the six other functions that load text 29803 (`sub_82955D58 sub_828FAB38 sub_828F3428 sub_829562F8 sub_829563A0 sub_828BCDF0`) logged nothing at the press
  (argument-change filter). SmartMenu list: update `sub_827A98B8`, object = r3 - 20, current index at +364; the index word is in the physical heap (0xA4D2C...). The code and the relabel diff are kept in
  work\dev\dormant_quit_entry (not in the repo): EXIT without a quit would be worse than SHOP.
- Menu facts: the real options pages are native code (no Lua `MScript`), `OPTIONS > GAMEPLAY > VISUAL PRESENTATION` has CAMERA CUTS (see the camera cuts notes).

### Update 2026-11-09 (later): SHOP -> EXIT stopped (Mods)

WWE '12's approach (hook of the menu "decide" `sub_8253C3F0`, entry record with the text id at +24 and the page at +8) does not carry over: a guest-memory scan for the
big-endian words 59170 (SHOP), 49000 (UNIVERSE) and 32860 (OPTIONS) finds them only in the text tables (`string.pac`: {id, offset, length} triplets), never in a menu
record, and no `li/ori ..., 59170` exists in the recompiled code. The main menu's A handler is therefore still unknown. Decision (Main): stop; the F10 menu's Quit button is the way out.
Dormant code (relabel + WM_CLOSE hook) stays outside the repo in work\dev\dormant_quit_entry.

### Update 2026-11-13: arena logo stretch limit (#36) first dynamic pass (Mods)

Path: CREATIONS > ARENA > NEW > STAGE DESIGN (accept first screen) > tab menu > EDIT LAYERS > EDIT PARTS > e.g. APRON (1ST) > LOGOS > MISC. LOGOS > first logo
-> placement mode ("ADJUST SIZE" = the right stick; with the keyboard Shift+Up/Down changes the logo's height; LB/RB rotate, X resets). Memdump/memdiff while stretching:
- two copies (0xA47065DC, 0xA475F1E4) of a float go 0.625 -> 0.96875 -> **1.25 and stay at 1.25** (saturated: the max), and 0xA475F2B4 goes 220 -> 242 -> **260 (max)**.
- The per-frame writer of the float is `sub_822B7120` (logo draw record builder: size = u16 at record+16476/+16478 * constant * f28/f29), the integer is written by the generic copy
  `sub_82AC3DE8` called from `sub_82331118` (huge 1311-line per-object update, 1 caller chain `sub_82331998 <- sub_82335D88`). The clamp itself (the code that stops at 1.25 / 260) was
  not found yet: it runs where the input changes the value, upstream of these copies. Next: write-trap the SOURCE of the integer (find the record whose +16476 word is 220 -> 260) or break on
  the input handler (stick -> size), then look for the `fcmpu`/`fsel` with 1.25 (0x3FA00000) or 260 in that function and hook the constant/compare behind a cvar.

### Update 2026-11-13 (later): #36 second pass, clamp not found (Mods)

- The saturating floats (0.625 -> 1.25, copies at 0xA47065DC / 0xA475F1E4, stable between sessions) and the size in pixels 220.0 -> 260.0 (0xA475F2B4, floats 0x435C0000 -> 0x43820000) are derived values:
  they are uploaded each frame by `sub_82AC3DE8` (called from `sub_82331118`, lr 0x82331824 / 0x8233261C) from a stack array (r4 = 0x7042F...; it is a constant/vertex upload, not a copy
  of the editor's own data), so the trap on the destination does not lead to the code that clamps.
- Searching the code for `260` immediates or a `1.25` pair gave only unrelated hits (floats are synthesized with lis/stw in the code, not read from a table).
- To continue: trap the input side. The stick/keyboard delta is applied by the placement-mode state function (called from the arena editor's per-frame function); a good start is a write trap on the
  record word the editor keeps for the logo (look for the integer at record+16476/+16478 in the `sub_822B7120` loop: u16 pairs, sizes in 1/N units) while changing the size, in a run with the probe
  from work\dev\dormant_arena_probe (not in the repo). Stopped at the 30 min budget; nothing committed for #36 besides these notes.

### Update 2026-11-14: SHOP -> EXIT, line-supplier trace attempt (Mods)

Method suggested by the 2K16/2K17 port (intercept the line provider by text id): the string table {id 59170 = 0xE722, offset 0x6486B, len 0x11} sits at guest 0xAA130978 (text bytes at table + 0x6486B = 0xAA19486B).
Read/write traps on those pages (all host views 1AA/1CA/1EA/20A..., during title -> main menu and during OPTIONS/back transitions) only see the inflate of the table (`sub_82B529A0` zlib, adler32
`sub_82B69DA8`, `sub_82B6C1F0`; loader chain `sub_82B3BCA0 <- sub_82B52670 <- sub_82B3BE10`): nobody reads the SHOP string bytes while the main menu is built or rebuilt, so the menu text is copied/laid out
before the title screen (or from a copy elsewhere). A static search for a binary-search style getter (`mulli 12` + halving + compare) found only a texture helper (`sub_82C218D0`), not the text getter.
Next idea (needs a build, not done): hook the table loader's consumers: log `sub_82B52670` callers and, after the table is inflated, scan the guest heap for a second copy of "SHOP" (ASCII, 0xEE8098 icon) and trap THAT.

### Update 2026-11-14: main menu SHOP -> EXIT works (Mods)

Method of the 2K16/2K17 ports (menu accessors by text id) applied to 2K15 TU4 (`quit_entry.cpp`, cvar `wwe2k15_quit_entry`, default false):
- `sub_827A0380(menu, group, item)` = GetMenuItemDesc (first word 0xFFFFFFFF = invalid, **text id at +24**), `sub_827A3718` = CheckMenuItemVisible, **`sub_827A3910(menu, group, item, msg_override)` =
  ConfirmCheckAndPopup** (builds the dialog request: +0 = 2 Yes/No, +84 message id: 30743, 30755, 30721, 29814 (Xbox Live not connected, id 35243), 30055, 30125, 30723; shows it through the dialog manager
  `[0x8xxxxxxx lis -31859 + 11972]` vtable +108). The main menu list is group 1, SHOP = item 7, descriptor text id **35178** (same as 2K16; the label string is 59170, so the first scan by 59170 was misleading).
- The hook returns 1 ("handled") for descriptor id 35178 and asks the app to show an ImGui "Quit the game?" Yes/No box (`settings_menu.h` quit-only mode: Left/Right then Enter, mouse, pad, Esc/B = No);
  Yes posts WM_CLOSE (`quit_game.h`). Everything else goes to the original. text_hook.cpp relabels the SHOP string EXIT (5 languages) under the same cvar. Xbox Live (35243) untouched.
- Tested (normal and native exe, windowed, separate profile): label shows EXIT; A -> the box (no network-error message); No/Esc keeps the game running; Yes quits; MY WWE, Xbox Live (greyed: normal message),
  UNIVERSE, OPTIONS do not quit. Not done: the game's own Yes/No dialog (DialogManager) instead of ImGui; the F10 menu has no switch for the cvar yet (default false).

### Update 2026-11-14 (later): EXIT entry on by default (Mods)

`wwe2k15_quit_entry` now defaults to true (F10 row "Main menu EXIT entry (replaces SHOP)", marked restart). The confirmation box starts on "No" (a plain Enter / A / Esc / B cancels; Left then Enter / A quits; mouse works;
pad: XInput D-pad/stick + A/B through the same ImGui keys as the F10 menu, not tested on a real pad). Labels checked in game in en / fr (QUITTER) / es (SALIR) / it (ESCI) / de (BEENDEN, replaces "<icon>-SHOP"):
the line is highlighted and aligned like the others; Xbox Live untouched. Tested normal + native: No keeps the game, Left+Enter quits.

## 2026-11-15 (Perf) #41 "very slow on Vega 3 iGPU, 2 cores / 4 threads": static analysis (no game run)
- Reporter data missing (version, renderer, log). Likely Ryzen 3 2200U/3200U or Athlon (Vega 3 = 3 CU GCN, ~1.0-1.2 GHz, single/dual-channel DDR4, 2c/4t).
- Stand-in numbers already measured here (this PC's iGPU is Raphael: 2 CU RDNA2 at ~2.2 GHz, DDR5): native holds 60 fps at 1080p/720p/540p/480p with GPU wait ~0 (see 2026-11-01 table), Chamber 6-man 60 fps. Vega 3 has roughly 0.7x its raw shader rate and much less memory bandwidth, so native at 540p/480p should be GPU-feasible; 720p borderline. The Xenos exe on an AMD iGPU is not usable (3-6 fps FSI, 14-18 fps host path, 2026-10-26): if the player runs `wwe2k15.exe` (renderer unknown), that alone explains "very slow".
- CPU is the likelier limit on 2c/4t at 2.5-3.4 GHz (a Zen 1/+ core is about half of this PC's single-thread): native costs ~80 % of one core on a fast CPU in a 1v1; the 2-core notes (2026-11-02/03) show 60 fps holds on 2 cores of a fast CPU, not on a slow one.
- Launcher/native auto resolution: `SvrRenderScale()` (svr_resources.cpp) keeps 720p on any INTEGRATED device and on discrete GPUs under 3.5 GB; it does not look at CU count or memory, and the launcher AUTO passes `--svr_render_scale=0`. No low-profile detection exists.
- Proposal "low profile" (diff for Launcher): in `SvrRenderScale()` auto branch, when the device is INTEGRATED and the CPU has <= 4 logical processors (or the GPU name contains "Vega 3/Vega 6/Vega 8"/"Radeon(TM) Vega" with < 6 CU if exposed), pick 540p; <= 2 logical processors: 480p. Launcher: first-start note "Weak PC detected: 540p, FXAA off; change in OPTIONS". Entrances at 60 fps already fall back by themselves (`wwe2k15_60fps_auto`). Needs player confirmation before defaults change.
- To measure on this PC when Main allows: native at `--svr_render_scale=480` and `--svr_gpu_device="AMD Radeon(TM) Graphics"` under a 2-core job cap (`jobcap.ps1`) plus a CPU clock handicap is not possible; the cap only limits cores, so fps would still be optimistic.

## 2026-11-15 (Perf) #41 low-end profile: code + test (iGPU "AMD Radeon(TM) Graphics", native exe)
- `svr_auto_lowend` (default true) in `SvrRenderScale()` (svr_resources.cpp): automatic resolution on an INTEGRATED GPU with <= 4 logical processors draws at 540p, <= 2 at 480p; log "SvR native: low-end PC detected (N logical processors, integrated GPU X): 540p|480p". Never when `svr_render_scale` is set (720 explicit included) nor with `svr_auto_lowend=false`. The "stays at 720p" line now also shows the processor count.
- Test hook `svr_lowend_cpu_count=N` pretends N processors. Note: the game resets its process affinity at start (`GetProcessAffinityMask` reports all 16 even when launched with affinity 3), so the count cannot be tested through affinity; real 2c/4t PCs report 4.
- Verified: count 2 -> 480p (853x480), 4 -> 540p (960x540), 6 -> 720p; 2 + `svr_render_scale=720` -> 720p, no low-end line; 2 + `svr_auto_lowend=false` -> 720p.
- Measurement (demo match, native, iGPU, process affinity 0x3 set 3 s after launch, window 1280x720): 480p = 59.3-59.8 fps, worst gap 30-37 ms (one 175 ms hitch), work 9.6-11.4 ms of 16.7 per frame; 720p = 59.8 fps, work 10.2-10.9 ms. gpu wait 0 in both. So on two cores of a FAST CPU the frame is CPU bound (about 10 ms) and resolution changes nothing: the low profile only helps a weak GPU. A Zen 1 2c/4t at 2.5-3.4 GHz (~0.5-0.6x single-thread) would need ~17-20 ms of work: 60 fps is out of reach there whatever the resolution; the realistic target is 30-45 fps. The profile avoids the GPU part of the problem (Vega 3), not the CPU one.

### 2026-11-15 (Mods): camera cuts options removed
Removed on 2026-11-15: no visible effect was ever proven (issues #19, #32, #42), user decision. `camera_cuts_hook.cpp`, the cvars `wwe2k15_camera_cuts_on_finishers/_on_holds/_diag` and the two F10 lines are gone (history keeps them); the game's own PAUSE > VISUAL PRESENTATION > CAMERA CUTS option is untouched. The analysis above is kept for reference.

### 2026-11-15 (Rendu) #33: the D3D worker's submits are not the cut

- The D3D worker queue is filled by `sub_82BC3FC8` (TU4), the GPU interrupt callback that
  `sub_82BB1930`/`sub_82BB0C70` write into the ring (callback address 0x82BC3FC8): it stores the item
  at context+92+(head&3)*4, bumps the head at +84 and sets the event at +60. The worker pops it in
  `sub_82BC4B50` and submits the next segment.
- Tried (diff kept in `work/dev/i33e_worker_gate.diff`, not committed): the worker waits in
  `sub_82BC4B50` while a helper `sub_82BA8358` call is writing (helper GPU waits excluded, else they
  deadlock for 50 ms each), and helpers wait for a submit in progress. With 0 worker timeouts the
  freeze still came at logo_loop3 round 1-2 (native). The bad buffer now starts right on the
  32-constant payload (`3ACCCCCD 3B360B61 ...`): the segment boundary fell between the type0 header
  and its payload, and the worker was not submitting then.
- So the segment end is decided on another path (segment close in the ring reserve / kick code,
  `sub_82BB1608` / `sub_82BB1080`, or the helper reserving less than it writes). #33 goes to 0.4.1;
  0.4.0 keeps the 3b4fae9 handshake.

## 2026-11-23 (Crash analysis): Showcase / cutscene crashes #39 #44 and freeze #45 (command list `sub_82AAFCE8`)
- Symbolised (v0.4.0-beta native exe + pdb): the crash of #44 (read 0x10000001C) is in `sub_82AAFCE8`, called by `sub_82AB0500`, itself called by the guest render-thread loop `sub_82AB05D8` (via `sub_82B28898`, `sub_82263DD8`). `sub_82AB0500` walks the game's command list (buffers at this+108, 68 bytes each, count this+132; each command = 16-byte units, size in words at cmd+8; type 104 ends a buffer, 105 ends the list) and calls `sub_82AAFCE8`, a 105-entry jump table.
- Crash: command type 43 = "call a method": object = low word of the 8 bytes at cmd+16 (cmd+20), then `obj->vtable[7](obj, [cmd+24], 0)` with no test. Fault address 0x1C = vtable word is 0 (+28): the object was freed or cleared while a command still pointed to it (cutscene object destroyed before its queued command ran; timing, more likely on slow / few-core PCs). Not a failed resource load: nothing in the code path touches files.
- Freeze #45 (all 4 samples): thread "XThread276C" (the same render thread as in #44, 1430 s CPU, 100 % busy) is spinning inside `sub_82AB0500` / `sub_82AAFCE8` (rip moves between the two). The loop only ends on type 104/105 and does no end-of-buffer check, so a corrupted size field (size+1 == 0: no advance) or a missing terminator loops for ever. Same family as the crash: a command buffer overwritten while being read. All other threads are waiting. This is the best-supported hypothesis, not proven (no memory dump).
- Guard (`crash_guards.cpp`, hook of `sub_82AAFCE8`, cvar `wwe2k15_crash_guards`): (1) type 43 whose object / vtable / method is not a valid guest code address (0x82000000-0x82FFFFFF) is skipped and logged ("crash guard: command-list call skipped"); (2) the same command run 200000 times in a row on a thread is turned into a type 104 terminator, which ends the buffer ("command list stuck").
- Tested: builds (build.ps1, both exes). NOT tested in game: no reproduction available (Showcase cutscene race); the effect on the players' crashes needs a report from #44 / #45 reporters with the next version. Skipping the call may leave a cutscene element undrawn for a frame instead of closing the game.

## 2026-11-23 (Perf) #41 follow-up: "30 fps mode" and first-launch shader preparation (offline study, code written but NOT built/tested)
- **No frame limiter exists in the 2K15 native build** (`wwe12_display.h` only declares the hook; `Wwe12DisplayOnFrame` is a stub that counts presents). A limiter that only delays presents would slow nothing down but also saves no CPU: the game's own timing struct (0x838DC7A8) drives logic and the swap interval. The clean way is the one entrances already use: ask the game for 30.
- Implementation (framerate_hook.cpp, cvar `wwe2k15_30fps`, default false): `sub_82AB14C8` (SetFrameRate) maps 60 -> 30 and 50 -> 25 (the game fills +8 fps, +28/+32/+36/+60/+64 steps, +40 ms per frame itself, so logic keeps real-time speed, as in entrances); `sub_82AB1668` ("drop to 30") and `sub_82AB1708` ("back to 60", which would otherwise restore 60 whenever the struct says 30) are skipped in this mode. F10 row "30 FPS mode (weak PCs)" (restart, experimental), no launcher key yet (ask Launcher: cvar `wwe2k15_30fps`). Not tested: match speed (no slow motion expected), input feel, menus, replays at 30; to check with `demo_measure.sh` (presents/s must read 30 and the demo must last the same wall time as at 60).
- **Shader preparation at first launch** (`wwe2k15_shader_cache.cpp`): the game requests its shaders as it creates them; workers (below-normal priority, `max(1, logical - 2)` threads: 2 on a 2c/4t) run XenosRecomp + DXC per shader; a draw whose shader is not ready waits (that shader is moved to the front of the queue) up to a timeout, which is the "freeze" the Ryzen 3 3250U player sees (609 shaders in 87 s on 2 threads, 0.14 s each vs ~2 s total here). Ideas, none measured: (a) when the machine has <= 4 logical processors use all of them for the first launch only (cache empty), since the player is waiting anyway; (b) request all 609 up front during the title screen instead of as meshes load (needs the list of keys: it is the game's own data, so it must be discovered at run time, not shipped; the cache file stays local and is never packaged); (c) show the launcher's "preparing shaders" note and keep the game window on the title until `done == queued` on weak machines (Launcher/Main decision); (d) the per-draw wait could skip the draw (as for failed shaders) after ~50 ms instead of freezing, accepting missing models for a few seconds. (d) is the cheapest to try and the one most likely to remove the gels; it needs a test with an empty cache and `jobcap.ps1`.

## 2026-11-23 (Perf) Shadows option (#41 request): how 2K17 does it, and what it would take on 2K15 (offline study)
- Source: the user's public repo iMrBurn/wwe2k17-pc (read only, `src/shadows.cpp` + its PORTING_PLAN, launcher side not read). `wwe2k17_shadows` (default true) is a **single function wrapper**: the guest function `sub_82ACF100` (2K17 build) = the ring-mat plane shadow composite pass ("yplaneshadowmap") is not called when the cvar is false (`ctx.r3 = 0; return;`). It is identified by **function address** (found by instruction similarity to 2K16 TU3 `sub_82B5F7F0`, 1.00 on 2764 instructions), not by shader hash/render target. The wrestlers' own depth shadow-map passes are kept on purpose ("no striped shadow acne on the wrestlers"). One log line.
- Gain: none proven. Their notes say the Windows GPU-engine load was 41 % with and without it ("cannot rank settings"); their timestamp breakdown (Intel UHD, 720p, 6.0 ms/frame) puts the shadow and reflection targets in the ~60 % of the frame that does not scale with resolution, without a separate shadow-pass figure. Motion blur: nothing in that repo's notes.
- On 2K15 the idea is the same engine family, so a similar pass very likely exists (the ring mat / floor shadow composite), but its TU4 address is unknown: it must be found (search the generated code for the 2K16/2K17 function shape: ~2.7 k instructions, called once per frame from the scene render function, sampling a shadow map and writing the mat; or use the native draw log `svr_draw_log` to find the draw group bound to a render target with depth-only/low-res format and bisect with the existing `svr_skip_shaders` dev cvar). Skipping at function level is cheap and safe once found; skipping by draw/shader is riskier (acne, black mat).
- Difficulty estimate: medium (1-2 sessions): 1) locate the function (static similarity or draw bisect, needs the PC), 2) hook with cvar `wwe2k15_shadows` (default true), 3) measure GPU ms with the `GPU time: busy` / `[perf]` lines at 480p on the iGPU and on a CPU-capped run, 4) F10 row + launcher key. Expected gain is uncertain (2K17 could not show one); on a CPU-bound 2c/4t PC (#41: Ryzen 3 3250U) it would help only if the skipped pass costs CPU (draw submission), which shrinks with fewer draws: measure draws/frame before/after. Motion blur: would be a post-process shader skip (separate study).
- Recommendation for 0.5: not guaranteed; worth including only if step 1-3 show >= 1 ms CPU or >= 2 ms GPU per frame at 480p. Do after the 30 fps mode and shader-wait work, which target the reported symptoms (30-36 fps, freezes) more directly.

## 2026-11-23 (Perf) #41 tests: 30 fps mode crashes, shader wait knob (no reproduction of the 87 s case)
- **30 fps mode (SetFrameRate 60 -> 30, cvar wwe2k15_30fps): NOT shippable yet.** The pacing is a clean 30.0 fps (log "SetFrameRate(60) -> 30"), but the game dies about 7 s after the title appears: "Unhandled guest access violation: read of guest 0x0" on a guest worker thread, faulting function `sub_829B15B8` (a stream/state-machine update: state 12, 5400, virtual call through `*(this+12)`, called from `sub_829A37D0`/`sub_829A0898`; it runs right after the usual failed open of `Sound\streaming_install.pck`). Same build at 60: no crash. Variants tried: skip drop/back-to-60 hooks, or keep them and re-apply 30 after "back to 60": same crash, so it is the 30 fps timing itself, not the hooks. Not explained (audio muted in the tests). Next idea if wanted: apply the 30 only once a match starts (call the game's own "drop to 30" `sub_82AB1668` at match load and skip "back to 60" until the match ends), which never exposes the title/stream code to 30. The work-in-progress patch is saved outside Git in `work/univ2k15/30fps_wip.patch`; the tree has no 30 fps code.
- **Shader wait knob** (committed, no behaviour change): cvar `svr_shader_wait_ms` (default 2000 = as before) replaces the hard-coded 2 s a draw waits for its run-time converted shader; a small value (e.g. 50) skips the draw for the frame and retries next frame.
- Test (empty shader cache, 1 conversion thread, Job-object CPU cap of 1 core, demo match): both settings behave the same here: 609 shaders in 16 s, 5-6 "a draw waited" lines of 5-113 ms (at 50 ms one draw "not ready, skipped"), first minute 52-60 fps with gaps of 60-260 ms, then 60 fps. The reporter's 87 s on a Ryzen 3 3250U could not be reproduced: this CPU converts a shader in ~0.026 s with the cap, the 3250U needs ~0.14 s each. So (d) is unproven; it is available as `--svr_shader_wait_ms=50` for the reporter to try, with a risk of objects missing for a moment while shaders convert.

### 2026-11-23 (Rendu) #33: render-thread segment close held during helpers, not enough

- `sub_82BB1608` (TU4) makes room in the ring and closes the current segment through
  `sub_82BB1280` (segment = device+15332 .. write pointer device+48, then an INDIRECT_BUFFER packet
  via `sub_82BB0B30` + `sub_82BB1080`). The render thread calls it from inside its ring wait
  `sub_82BB0180`, where the handshake parks it.
- Tried (diff `work/dev/i33f_kick_hold.diff`, not committed): when the parked render thread calls
  `sub_82BB1608`, it leaves the park and waits for a running helper first. It acted (86 closes held,
  0 over 100 ms) but native logo_loop3 still froze at round 1 with the same bad buffer (starts on
  the constants `3ACCCCCD 3B360B61 ...`).
- Note: `sub_82BA8358` itself only writes a short register packet (and may call `sub_82BB1608` and
  `sub_82BB0180`); the 32-constant rect-list packet that gets split is not written in its own body.
  Next: find which function writes `001F4000` + 32 constants + the rect list in that frame, on which
  thread, and whether it reserves header and payload separately (a close between two of its own
  reserves would split it with no other thread involved).

## 2026-11-30 (Launcher): a bare modifier key cannot be bound (issue #46)

- Symptom: binding Shift or Ctrl alone to LT (or any button) never fired; the player's submissions stopped answering.
- Cause (SDK `src/input/mnk/mnk_input_driver.cpp`, `TokenPressed`): modifier matching is exact. A bind token
  "Shift" has no "+" so `TakeModifiers` leaves it alone and it is read as the key `kShift` with `want = 0`, but while
  Shift is held `LiveModifiers()` is `kModShift`, so `want != live_mods` was always true.
- Fix: parse the key first and, when it is itself `kShift` / `kControl` / `kMenu`, clear that modifier's own bit from
  the live mask before comparing. "Shift+Up", "Up" and "Ctrl+Shift" keep their meaning. Patch:
  `port/patches/rexglue-sdk-mnk-modifier-bind.patch` (applies on c94f5eb with the other patches).
- Status: SDK edited, patch written and checked to apply; not yet rebuilt or tested in game (needs the PC).

## 2026-12-07 (Crash analysis): #48 CM Punk vs Triple H (Kevin Nash interference), null read 0x10
- v0.5.0-beta native map (`C:\Dev\work_symbols\v0.5.0-beta`, no exe there: symbolised by hand with the .map file): fault `sub_82AA9A98`+0x1A, called from `sub_82AAFCE8`+0x1263 <- `sub_82AA1F10` <- `sub_82AB0500`: the same render-thread command list as #44 (see 2026-11-23). It is command type 9: `sub_82AA9A98(obj = low word of [cmd+16])`, which does `lwz [obj+16]` then `[[obj+16]+532]`. Fault 0x10 = obj NULL. Same family: a queued command whose object is gone (here probably the interference / second wrestler's object during the entrance-to-match switch).
- Guard added in `crash_guards.cpp` (hook of `sub_82AA9A98`: NULL obj or NULL [obj+16] -> skip, logged "crash guard: sub_82AA9A98 skipped"). NOT built and NOT tested (Main asked for no build/launch without OK).
- Triple H model glitch at match start: not analysed (needs the report's screenshot / a run); no code evidence either way.

### 2026-12-07 (Rendu) #33: who writes the 32-constant packet that gets split (offline)

- The packet is written by `sub_82BB7F20` (TU4): the shader-constant flush (register base in r5:
  0x4000 vertex/ALU, 0x4400 pixel; dirty bitmask in r4). It is called by the draw paths
  `sub_82BB39B0`, `sub_82BB4060`, `sub_82BB4480`, by `sub_82BA8F30`, and by the rect-list draws
  `sub_82BABC80` / `sub_82BAC140` (these also write the `C0012201` DRAW_INDX rect list).
  `sub_82BABC80` is reached from 7 places (`sub_8277FB40`, `sub_82B15D50`, `sub_82B19858`,
  `sub_82B199D8`, `sub_82B19B98`, `sub_82BAD3E0`, `sub_832E6C40`); `sub_82BAC140` from `sub_82AAEB00`.
  Not from `sub_82BA8358`, which only writes a short register packet.
- How it splits: `sub_82BB7F20` loads the shared write pointer (device+48) into a register, writes
  the type-0 header and the constants through that local copy, and stores it back to device+48
  only at the end. When it is short of room it calls `sub_82BB7548`, which first stores the
  pointer, then `sub_82BB1608` (close + make room), then reloads it: a close by the SAME thread is
  always at a packet boundary. So "header in one segment, constants at the start of the next"
  needs ANOTHER thread to close the segment (`sub_82BB1280`: segment = device+15332 .. device+48,
  then a new segment start after its INDIRECT_BUFFER packet) inside that window. The close sees the
  stale device+48 and writes its own packet over the place being written, and the new segment
  starts in the middle of the constants. This matches every bad buffer logged (2026-11-15 and
  2026-11-23).
- So a second thread uses the D3D device while the render thread draws, through a path the
  0.4.0 handshake does not cover (it only covers `sub_82BA8358`). The fixes tried so far
  (worker submit gate, render-thread close held during helpers) could not cover it.
- Next test (needs the PC): (1) a probe on `sub_82BB7F20` and `sub_82BB1280` logging the
  thread and the caller (lr) whenever the thread is not the render thread; (2) a candidate fix
  behind `wwe2k15_d3d_ring_lock`: one recursive lock taken by `sub_82BB7F20` and by `sub_82BB1280`,
  so a segment is never closed while another thread is in the middle of a constant upload (the
  same thread may still close from inside, through `sub_82BB7548`). The probe tells whether more
  writers with a cached pointer must be added to the lock.

## 2026-12-07 (Perf) #47 study (i7-4710HQ 4c/8t, GTX 860M, native 720p, .iso, accented user path): offline only, nothing built or run
No log of #47 was available to me (GitHub is Main's): the points below come from reading the code and the older notes; ask the player for the log of one match (first and second run).
1) Resolution: a discrete GPU with under 3.5 GB of video memory stays at 720p in automatic mode (`SvrRenderScale`, deliberate, 2026-11). A GTX 860M (about 1.2 TFLOPS) at 45-55 fps in the ring is GPU-bound; the cheap answer for this player is the launcher's 540p choice (`svr_render_scale=540`), not a code change. Making 540p automatic for every small discrete GPU would lower the picture of RX 560 / GT 1030 PCs that hold 60: not proposed.
2) Persistent caches and the accented path (possible, unconfirmed): `native_shaders.bin` (`_wfopen`), `pipelines.bin` (std::filesystem) are wide-safe, but `device.cpp:344` hands the driver pipeline cache folder to plume as `(exe folder / "cache").string()`, i.e. the ANSI code page, and the plume patch stores it in a `std::string`. A user-folder character outside the Windows code page becomes `?`, the folder cannot be created, and the driver cache is silently never saved or loaded: every launch recompiles every pipeline (entrance / finisher / pre-match hitches come back each time on a slow driver). Safe fix: pass `u8string()` and build the path with `std::filesystem::u8path` inside the plume patch (and log whether the cache file was opened). Needs one tester check: does `cache\*.vk.pcache` exist next to the exe after a match?
3) Slow loading from .iso: `DiscImageDevice` maps the whole image (`MappedMemory`, read-only) and `DiscImageFile::ReadSync` is a `memcpy` from the mapping, so every first touch is a page fault served by the disk in small pieces; on a hard disk or a laptop 5400 rpm drive that is the cost of a load (an unpacked folder reads with big sequential ReadFile calls). Safe fix (SDK patch, disc-image): call `PrefetchVirtualMemory` on the requested range (up to a few MB) before the copy, so the OS issues one large read. Read-only, no change to the data returned; a loading-time A/B needs the ISO on a hard disk (the test ISO here is on an SSD, so no gain would show: ask the player the drive type, and whether a game folder instead of the ISO loads faster).
4) CPU for 4 cores / 8 threads: nothing to change. Shader conversion uses `logical - 2` = 6 threads at below-normal priority, the old 2-core profiles (2026-10-30, 2026-11-03) show 1v1 and 4-way at about 1 core of work; a 4c/8t Haswell is not CPU-bound at 45-55 fps with a GPU this size.
Proposed wins, in order: (a) UTF-8 cache folder for plume (smallest, helps hitches on every later run if the cause is real); (b) ISO prefetch (helps loading on hard disks). Neither built yet: waiting for Main's go for the build and a short test.

## 2026-12-07 (Perf) #47 wins A and B coded (not built, not run)
A) Driver pipeline cache folder in UTF-8: `device.cpp` passes `u8string()`; `plume-pipeline-cache.patch` rebuilt (plume e0c8871 + reblue patch, applies) builds every path with `std::filesystem::u8path` and prints to stderr if the folder cannot be created or the file cannot be written. Also copied into `C:\Dev\native-deps\plume`.
B) `rexglue-sdk-disc-image-prefetch.patch` (applies on c94f5eb): `DiscImageFile::ReadSync` calls `PrefetchVirtualMemory` (reads of 64 KB or more, at most 16 MB per call) before the memcpy from the mapped image. SDK tree edited; SDK rebuild/install needed (`build.ps1 -Sdk`).
To test (needs the PC slot): build with -Sdk; run once from a folder whose name has accents and non-Latin letters and check that `cache\*.vk.pcache` is written; ISO load A/B only shows on a hard disk.

### 2026-12-19 (Rendu) #33 probe run: no cross-thread close during a constant upload

- Probe (diff `work/dev/i33g_upload_probe_lock.diff`, log `work/dev/i33g_probe_run.log`, not
  committed) hooking `sub_82BB7F20` (constant upload) and `sub_82BB1280` (segment close), native,
  separate user_data_root, logo_loop3. The freeze came at round 2 with the usual bad buffer
  (starts on `3ACCCCCD 3B360B61 ...`).
- What it showed over 8.8 million calls:
  - every constant upload ran on the render thread;
  - only two threads ever closed a segment, the render thread and the main thread (helper path,
    `sub_82BB1608` -> `sub_82BB1280`, 13 times);
  - 0 closes while another thread was inside an upload.
- So the 2026-12-07 hypothesis (a close by another thread inside `sub_82BB7F20`'s cached-pointer
  window) is wrong for this repro, and the candidate lock was not tried (it can only act on an
  overlap that does not happen).
- Still open: what puts the next segment start on the constants. Leads: the main thread's own
  writes (`sub_82BA8358` and its callees write at device+48 while the render thread is parked in
  `sub_82BB0180`, which `sub_82BB1608` reaches from inside `sub_82BB7548` during an upload); or a
  segment that the SDK command processor reads with the wrong length (dropping the last dwords of
  the previous segment). Next step: log, at each close, the segment start/end and the dwords around
  the boundary, and compare them with the bad buffer the command processor reports.

### 2026-12-19 (Rendu, later) #33 offline: the split is not inside the game's own upload code

- `sub_82BB7548` (the "not enough room" path of `sub_82BB7F20`) splits a big constant upload
  cleanly: each piece gets its own type-0 header with its own count (a multiple of 16), the
  pointer is stored, then `sub_82BB1608` closes and the loop goes on with a new header. So no
  same-thread split comes from the upload code.
- Geometry of every bad buffer: the new segment starts 8 dwords after the end of the previous
  one. That is the kick record `sub_82BB1280` writes at the old end (through `sub_82BB0B30` and
  `sub_82BB1080`), then padding up to 32 bytes (new start = (end + 16 + 31) & ~31). So the previous
  segment really ended right after a type-0 header and some of its constants, and the closer
  wrote its record over the next constants. Whoever closed it saw device+48 pointing into the
  middle of a packet.
- Next probe (coded, not built: `work/dev/i33h_segment_check.diff`, cvar `wwe2k15_d3d_segment_check`,
  off by default): at every `sub_82BB1280` call it walks the segment about to be closed and, when
  the last packet runs past the end, logs the closing thread, its caller and the guest call
  chain. That names the code path that closes in the middle of a packet, at the moment it does.

## 2026-12-19 (Perf) #47 wins A and B tested (RTX 5070 Ti, windowed 1280x720, muted, separate user_data_root, save hashes identical before/after)
Build: `build.ps1 -Sdk` OK (needs the VS Installer dir in PATH, else vcvars cannot find vswhere). Test exe folder with accents and Cyrillic (`Tést_Жук`):
- A: native 1v1 from a TU4 folder: `cache\a69b...vk.pcache` (4 MB) written in that folder; 60 fps in the match, no error. (The old code is not available to compare; a name that the ANSI page cannot encode is the case it could not handle.)
- B: same folder, `--game_data_root=...\WWE2K15-test.iso` (7.6 GB, on SSD, log "Disc image: title update read from ..."): boots in 6.2 s to the first pacing line (same as the folder run, 6.2 s), 1v1 match reached at 60 fps. No speed claim: SSD only; the prefetch matters on a hard disk.
Note: ab3.sh forces its own `--game_data_root`; for an ISO run use a copy of it without that argument (work/dev/ab3_iso.sh).

### 2026-12-27 (Rendu) #33 segment-check run: the render thread closes a cut segment

- Run of the segment-check probe (native, separate user_data_root, logo_loop3). At round 2 the
  check found a segment whose last packet was cut, but the probe then crashed the game while
  logging: its guest call-chain walk read past the top of the stack (guest 0x70530000, uncommitted).
  Crash report and log: `work/dev/i33h_run1_crash.txt`, `work/dev/i33h_run1.log`.
- Still a result: the faulting frame is the hook on `sub_82BB1280`, called from `sub_82BB1608`, on
  thread F8000058 = the render thread. So the cut segment was closed by the render thread itself,
  through the generic "make room" path. Not by the main thread, not by the D3D worker.
- The probe is fixed (each guest read of the chain is checked with VirtualQuery first; diff
  `work/dev/i33h_segment_check.diff`, not built). The next run should log the caller and the call
  chain, i.e. which render-thread function leaves the write pointer in the middle of a packet.

### 2026-12-27 (Rendu, second run) #33: the segment trailer is overwritten by a constant upload

- Second segment-check run (native, logo_loop3, log `work/dev/i33h_run2.log`): 55073 closes checked,
  1 flagged. Closer: the render thread, chain 82BAE5D0 (`sub_82BADF20`, Swap) <- 82B1D2C8 <-
  82AA2F4C <- 82AB0910 (render loop). **Swap is not the culprit**: that segment (B2B878C0) already
  STARTED on the constants, so it is the segment after the damage.
- **Correction of the entry above:** the first run's crash frame was most likely this same late
  close. It does not show that the render thread made the cut, nor clear the main thread.
- The damaged segments themselves passed the check. In 12CCDD80 (6208 dwords) the constant header
  and 8 constants, with 3 padding dwords, fill exactly the last 12 dwords. 12 dwords is the size of
  the trailer (fence writes) that `sub_82BB0B30` adds during `sub_82BB1280`. So the close was made
  at a valid packet boundary, and a constant upload was then written from the same old
  device+48 over the trailer. The fences are lost, hence the endless wait.
- So two threads do overlap: one closes, another uploads. The 2026-12-19 probe reported 0 because
  it only looked for an upload already running when a close began, not for one starting during it.
  Dropping the upload/close lock on that basis was wrong; it was never tried.
- Suspect, not proven: the main thread (13 closes on 12-19, uploads all on the render thread).
  `sub_82BB0180` (fence wait) calls `sub_82BB1608` when the fence is the current one, with no check
  of the device's owner thread (device+11016). It is also reached outside `sub_82BA8358`
  (`sub_82BB0250`, `sub_82BB02B0`, `sub_82BA7EC0`), which the handshake does not cover.
- Next run (`work/dev/i33i_probe_lock.diff`, not built): probe both orders with the call chain of
  each non-render close, then the same loop with `wwe2k15_d3d_upload_lock` on.

## 2026-12-27 (Mods) 1.0 study, offline: custom music, titantron (K), logo slots (L)

**Custom music (ready to build, not built, not tested).** The game has the same Xbox "user playlist" calls as WWE '12:
enumerator `sub_82D15270` (XMP message 0x70025, open/close 0x70026/0x70027, 820-byte records; callers `sub_832549F0`,
80 records, and `sub_829E95A0`, 25 records) and play `sub_82D14AF8` (0x7003B, caller `sub_829E9868`). So WWE '12's
`rexglue-sdk-xmp-music.patch` is copied to `port/patches/` (only the record tag changed to "2K15"). `git apply --check`
passes on the current SDK; the SDK checkout is NOT modified yet. To do with the build slot: apply, `build.ps1 -Sdk`,
put mp3 files in `music\` next to the exe, pick USER PLAYLIST in Create an Entrance, check menu preview, entrance,
victory scene and the game's own sound afterwards (`xmp_music_report_playing` stays false unless 2K15 needs it; WWE '12
also needed `rexglue-sdk-audio-flow.patch` for a load freeze, not taken here until seen). Then: `music` folder in the
package, one line in the READMEs, launcher page (Launcher chat).

**Titantron from MP4 (K).** Titantrons are `movies\titantron\<ent|bel|cre|tag|uni>_NNNN_v_w.bk2`: Bink 2 (`KB2i`),
320x320 (belts 880x720), 29.97 fps, no audio. A custom `.bk2` already works through `mods\`. Converting MP4 to Bink 2
needs RAD's licensee encoder, so the only route is to decode the MP4 on the host and write its frames over Bink's
output. Game-side player (object: +12 HBINK, +16 state, +32/+36 per-buffer info, +56 open flags, +64 path):
open `sub_82771CF0` -> `sub_83538088`(path, flags); frame buffers `sub_827717F0` -> `sub_83534938`; close
`sub_82771790` -> `sub_83538DA8`; service loop `sub_82772158` / `sub_82772200`. Not identified yet: the decode call
and the plane layout (Y/cR/cB pointers and pitches). Next step needs the game: a log hook on open and frame buffers.

**100 logo slots (L).** The grid is 2 pages x 10. The slot count lives in the save data and in the menu; WWE '12 rated
the same change risky (saves). Not studied further offline; next step is to find the slot array in memory with two
saves that differ by one logo. Do it on a copy of the save only.

## 2026-12-29 (Mods) Mod Maker v1 written (not compiled), logo slots (L) studied

**Mod Maker v1** (`port/src/modmaker/`, CMake option `WWE2K15_MODMAKER`, OFF by default; written offline, **never
compiled or run**). `svrfmt/` + `bpe_like.h` are copies from WWE '12 PC (Kaiko's readers, MIT, checked in his
repository; licence in `port/third_party/licenses`); `mod_core.h` and `modmaker.cpp` are ours. It lists the game's
`pac\` archives (XCTD decoded with libmspack's lzxd), shows a tree, previews DDS and texture lists, exports, replaces
a texture from PNG/JPG/DDS (same size, format and mip count) or any leaf entry, then writes `mods\pac\...` or a
`.svrmod`. A `.svrmod` holds only the author's new data and where it goes (`type=patch`); installing rebuilds the
player's own archive (so no game data travels; this replaces the plan's `files/` idea). Entries are written over the
original in place and may not grow (plist360.arc lists each entry's sector and size).
Since the launcher's MODS page (`launcher/mods.h`), the Mod Maker installs the same way (into `mods\.svrmods`, then
`mods\pac` rebuilt from the game's files); it no longer writes or deletes `mods\pac` itself (not compiled either).
To try with the build slot: configure with `-DWWE2K15_MODMAKER=ON`; (1) browse, (2) replace one menu picture in an
uncompressed archive (`pac\menu\menu.pac`), look in game, (3) same in a compressed one (`game2dHD.pac`): it is
written back with stored XCTD chunks, which the game may or may not read (fallback to try: a plain EPK8).
Not done: `.iso` games, titantron/music per superstar, launcher Mods page for `.svrmod`, packaging.

**Logo slots (L).** 2K15 does have `00000001\00PaintTool.pt\SaveData.Dat` (this corrects the 2026-10-27 note). Read
from the save made by the logo tests: 4 `ZLIB` blocks of 1,644,043 bytes = 12-byte header + **20 records of 0x50468
bytes** (w, h at +0x40/+0x44, pixels at +0x48; total 6,576,172 = 0x64582C). In TU4 the record size appears in 29
functions, the total in 20, the count 20 is a literal in loops (e.g. `sub_8327F408`), pages are `page * 10`
(`sub_82911138`) and `sub_832A0538` sums the data (checksum). Going to 100 in place = 33 MB buffers, every one of
those sites, the UI pages and the file format: not advised (breaks saves).
Cheaper route to 100: **5 banks of 20**, swapping the `00PaintTool.pt` folder (launcher SAVES page or F10, game at the
main menu), no game code touched. Open question to test first: does an attire that uses a logo keep its own copy, or
the slot number (then banks would change its picture)?

## 2027 (Launcher): roadmap 1.0, items C, D (coded), A, B (studied)

- C (10 slots, export / import) and D (Xbox 360 saves): `port/src/launcher/save_archive.h` and `saves_ui.inl`
  (SAVES page). Slots are copies of the profile folder under `<user data>\slots\NN\`; export is a stored .zip of
  `<XUID>\545408B6\...`; import goes to this PC's profile. An Xbox 360 save is an STFS package (title 545408B6,
  content type 1): unpacked to `00000001\SaveData.dat\` with the runtime's 0x148-byte `.header`. Every replacement
  backs up the current save first. NOT built or tested yet. Open question: whether 2K15 accepts a SaveData.Dat made
  on another console / profile (needs a real Xbox 360 save from a player).
- A (in-game graphics menu): already there, F10 or Back + Start (`settings_menu.h`): full screen, resolution,
  anti-aliasing, vsync, entrances at 60 fps, FPS counter. Missing: anisotropic filtering (`bd_anisotropy` native,
  `anisotropic_override` Xenos), GPU choice. The game's own menus would need reverse engineering of its option screens.
- B (mouse in the game menus): the console UI has no pointer and no hit rectangles are known, so pointing at items
  is a deep reverse-engineering job. Cheap version: the SDK mnk driver already accepts `LMB` / `RMB` / `MMB` as
  bind tokens, so a launcher checkbox can add LMB to A and RMB to B (keyboard mode). The wheel is not read by the
  driver (small SDK patch to scroll menus with it).

### 2026-12-27 (Mods) attire entrances and Superstar Looks, offline study
- `pac\ch\chNNN.pac` is XCTD-compressed (unpacked copies and `xdec.exe` in `C:\Dev\work_2k15_unpacked`); inside it is an
  EPK8 of `EMD ` entries named like WWE '12: superstar 100 has `00010002` and `00010012` (attires 1 and 2, kind 2),
  superstar 101 has `00010102`. So WWE '12's attire mod idea (`modmaker/attire_mod.h`: replace or add one
  `000NNNAK` entry) applies to the data layout. Writing back needs an XCTD (or plain EPK8, to be tested) writer.
- **Entrance per attire:** entrances are `evt\Entrance00-08.pac` (EPK8, `EVP2`/`EVZ `) and titantrons are chosen by
  number; where the game reads a superstar's entrance number at match load is not found. Needs the game: watch the
  Create-an-Entrance assignment in memory, then hook the read and switch it by the selected attire. No file-only way.
- **Superstar Looks** (CAW parts on stock superstars): stock superstars are whole `EMD ` models, not CAW part lists, so
  there is no in-game switch to turn on. Realistic route: the Mod Maker adds meshes/textures to an attire entry
  (offline, needs the model writer). In-game Superstar Threads already covers recolouring.

## 2026-12-27 (Showcase + Gameplay): offline study for 1.0 (nothing built or run)

### Showcase: the dead-object command family (#39 #44 #45 #48)
- The command list is written by ~80 "builder" functions, one per type. Type 43 = `sub_82AABFB8`, type 9 = `sub_82AABEF0`: both copy an 8-byte handle {x, object} given by the caller into cmd+16/+20. They have hundreds of callers, so the dead object cannot be named statically.
- Render loop `sub_82AB05D8`: wakes worker threads (`sub_82B362F0`), runs the list of the previous frame (`sub_82AB0500`), then waits for the workers (`sub_82B36298`) and swaps buffers. A queued object must therefore outlive one frame.
- Next step (code + one run, not done): hook the two builders and log the caller (lr) when the object or its vtable is already 0 at queue time. That says "queued dead" or "died after queuing" and names the subsystem.
- Lead, unproven: the port keeps at 60 fps every scene the game drops to 30 (`wwe2k15_60fps`, default true). WWE '12 PC keeps its story cinematics (Road to WrestleMania, Create a Story) at the console's 30 because of a bug at 60 (its #63). Reporters can test by unticking "Entrances at 60 fps"; a Showcase run log would show whether cutscenes go through `sub_82AB1668`.
- Jarrod's 2K14 changelog: no fix for dead objects in cutscenes. Its two related entries are already covered (job hand-off order) or are about its own decompressor.

### Gameplay items: first-pass feasibility (from code structure and WWE '12 notes; no 2K15 function located yet unless said)
| Item | Verdict | What it needs / risk |
|---|---|---|
| Match camera choice | feasible, not sized | 2K15 has the same "CameraAIDirectorThread" as WWE '12 (string 0x82001018); WWE '12 only studied it. Find the director, then add fixed angles. |
| Free match rules / unrestricted | likely feasible | WWE '12 did it (`wwe12_mc_unlock`, per-match-type tables that grey rows out). Find the 2K15 tables. Rules needing an object the match does not load may crash: keep behind a launcher option. |
| Same superstar twice | uncertain, medium | Lift the selection check; the risk is two copies sharing textures / names / save data. Needs an in-game probe. |
| Royal Rumble arena select | likely feasible | Menu restriction to find; custom arenas to test (ring-side objects). |
| Royal Rumble surprise entrants | uncertain, medium | Change the entrant list before the match; WWE '12 never coded it. |
| Women's Chamber / Rumble / MITB | likely feasible, medium | Gender filter on match type / selection; ladder and pod animations with Divas must be seen in game. |
| AI sliders | uncertain | Adding in-game rows is hard; exposing AI values in the F10 menu is easier once the values are found. |
| Swap wrestler mid-match | hard | Never done in WWE '12 either (teams, camera, loading). Do last or drop. |

## 2026-12-27 (Perf) Road to 1.0, point 1 (more native, less CPU) and F (skip intros, faster loading): candidates
Offline only; nothing built or run. Ideas checked against Jarrod's 2K14 changelog (docs/release/CHANGELOG.md,
github.com/Jarrodfeng/wwe2k14-recomp, BSD-3-Clause; credit it for any idea taken).

| # | Candidate | Expected | Risk | How to measure |
|---|---|---|---|---|
| 1 | PGO (profile-guided build) of the exes: recompiled game code, renderer, plume. Never tried here | CPU time per frame down, no behaviour change; size of the gain unknown | Low (compiler only). Build time, profile must be remade after big code changes | ab3.sh, 2-core affinity: per-thread CPU and the [perf] "work" ms, same match, before/after; fatal4.sh |
| 2 | Native CPU skinning loops (`sub_82477F80` family) and half-float pack `sub_82B0F440` (Jarrod v0.2.6: -40 % on that thread, v0.3.0) | 1-2 % of a core in 1v1, more with 6+ wrestlers | High: must be bit-identical | sampler.ps1 on the Chamber; memory compare against the recompiled function |
| 3 | Render on a second core: let the game continue while the renderer records (Jarrod 0.5.4.1 / 0.5.4.2) | Up to a third of frame time on CPU-bound PCs | High: threading in our renderer (and #33 is still open) | "work" ms on 2 and 4 cores |
| 4 | Skip the boot intro videos (F) | Tens of seconds per launch | Low to medium: the video player of the boot sequence is not identified yet (only `movies\wwe15logo_title.bk2` is a loose file) | Timeline from launch to "PRESS START": screenshots every 2 s plus an NtReadFile log |
| 5 | Faster match loading (F) | Unknown: 2026-11-05 showed the load is paced by the game's frame-driven scheduler, not disk or CPU; no small hook found | Medium | [load] lines, PLAY-to-gameplay time |

Not candidates: codegen register options (tried 2026-10-26, no gain / hang), constant upload byte-swap
vectorising (2026-10-30, no gain), a removal of the console layer (not a 1.0 goal).

Coded (not built): item 1, opt-in. `build.ps1 -Pgo generate` (instrumented exes; `pgo_flush.cpp` rewrites
`pgo-<pid>.profraw` every 20 s in the working folder because a killed game never writes it), then
`llvm-profdata merge -o work\pgo\wwe2k15.profdata <dir>\pgo-*.profraw`, then
`build.ps1 -Pgo use -PgoProfile C:\Dev\wwe2k15-pc2\work\pgo\wwe2k15.profdata`. A plain `build.ps1` resets it.
The profile stays out of Git; releases would need it on the build PC. Each switch is a full rebuild of the
shared build folder (about 17 min): do it only in a Perf slot and end with the build the others expect.

## 2026-12-27 (Rendu) Roadmap H (21:9) and I (more than 60 fps): offline study, nothing built or tested

### H. 21:9 (and true 16:10): feasible, native renderer only
- 2K15 has the same camera design as WWE '12, where this is already shipped (`wwe12_widescreen.cpp`,
  its `docs/format_16_10.md`; adapted there from Kaiko's SvR 2011 port, credit needed here too).
- The 16:9 ratio is one constant in the whole image: `0x820263A0` (3FE38E39). The 4:3 one is
  0x82003D14. Mode choice: 0x838DC7A8 + 4 (0 = 4:3, 1 = 16:9). Six functions read the 16:9 value:
  - `sub_82AAE060`: camera projection (vertical FOV +512, near +500, far +504, perspective when
    +480 = 0), the twin of '12's `sub_82824370`;
  - `sub_827527C0`: volume built from the current camera's same fields, most likely culling;
  - `sub_82757148`, `sub_827574B0`, `sub_82756B90`: most likely the shadow fit;
  - `sub_826C6AC8`: role not identified.
- 21:9 only needs a wider ratio there; 16:10 also needs the vertical FOV widened.
- The larger part is on our side, to port from '12 (its commits 1ec0082 and a11e428): scene targets
  with separate X/Y scales, HUD sprites kept in the middle 16:9 band, menus and videos kept 16:9 with
  black bars, presentation in the scene's shape. The '12 notes list 21:9 with the HUD as not yet
  confirmed, so it is a starting point, not a proven result.
- To check in game: things popping at the sides, crowd and arena edges the 16:9 cameras never showed,
  shadows at the sides, entrances, replays.

### I. More than 60 fps: uncertain, experiment only
- The logic runs once per drawn frame. SetFrameRate (`sub_82AB14C8`) only knows 25/30/50/60; any
  other value is ignored. A 120 mode would have to write the timing struct (0x838DC7A8) itself:
  +8 = 120, +60 = 0.5 (frame step, 1.0 at 60), +28/+32/+36/+64/+40 to match.
- What reads it (static count, approximate): the step +60 in about 290 functions, the seconds per
  frame +32 in 160, the integer fps +8 in 258. Code that follows them should keep its speed. Code
  that counts whole frames without them would run twice as fast; how much there is, is unknown.
  WWE '12's 30 fps mode already showed moves looking off with another step.
- The emulated vblank must also follow (SDK `graphics_system.cpp`, 60 Hz timer), and the CPU does the
  game logic twice as often.
- Other way: keep the logic at 60 and draw interpolated frames in between. No speed risk, but it needs
  every object's previous and current transforms from the renderer: a large job.
- Proposed first step, about one PC slot: a hidden `wwe2k15_fps_test = 120` in a 1v1, timing the match
  clock, a walk across the ring and one move against 60. If those three differ, stop there.

### 2026-12-27 (later): diagnostic and first step on free match rules (code only, not built, not run)
- `crash_guards.cpp`: hooks of the two command builders (`sub_82AABEF0` type 9, `sub_82AABFB8` type 43). An object already NULL / cleared at queue time logs "crash guard: dead object queued ... queued by lr"; an object that dies later gets "queued by lr" in the two guard messages. At the next run, look for these lines and map the lr to a function.
- Free match rules picked first (Royal Rumble arena select: the game has `MatchUp_RR_NoArena` variants, built by `sub_82A096A8` with the same flags as `MatchUp_RR`, so the arena restriction is not in that factory; not found).
- 2K15 has screen classes `MatchCreator_Rules` (ctor `sub_82A0BAC8`, vtable 0x82057158) and `MatchCreator_WinCondition` (ctor `sub_82A0CC40`, vtable 0x820571E0), factory `sub_82A09030`. Not known yet: whether a menu reaches them, and where rows are allowed / greyed.
- New `match_rules_probe.cpp` (cvar `wwe2k15_match_rules_probe`, default false): logs these two screens' objects at build and setup. Run: open every match options / rules screen for a few match types with the cvar on, then read the `[rules]` lines.
- Both files pass `clang-cl -fsyntax-only` (no object written, build folder untouched).

## 2026-12-27 (Rendu) #33: who closes the segment, a bug in our handshake, and two fixes that fail

- **Closer named** (probe `work/dev/i33j_probe_chain_lock.diff`). Every close outside the render
  thread during the logo screens is a helper call: `sub_82BA8358` -> fence wait `sub_82BB0180` ->
  `sub_82BB1608` -> `sub_82BB1280`. Just before the freeze (run `i33i_run1.log`): "render thread starts
  a constant upload (caller 82BABD0C) while the main thread closes a segment", the only overlap in
  6.4 million calls.
- **Bug in our handshake, there since 5a6babf (0.3.5).** `RenderWaitScope` counts nested waits in
  but only the outermost one counts itself out. After the first nested wait (`sub_82BB0180` ->
  `sub_82BB1608` -> `sub_82BB0180`) the depth never returns to zero and the render thread stays marked
  as parked. From then on helpers run at any time: `wwe2k15_d3d_ring_lock` protects almost nothing.
  "0 render park timeouts" in the logs was a symptom of this, not a good sign.
- **Repairing the count makes loading slow** (16-20 fps, helpers go on alone after their 50 ms).
  Tried with polling, and with a mutex + condition variable that also parks in the title's
  WaitForSingleObjectEx (`sub_82263CA0`) (`work/dev/i33k_handshake_cv.diff`). Same result. Why the render
  thread is not parked during those 50 ms is NOT understood; stack scans show it under
  `sub_82B36298` (wait for the job threads) and one of those job threads is the waiting helper.
- **Upload/close lock: does not fix it** (`work/dev/i33l_upload_lock_final.diff`: one lock around
  `sub_82BB7F20` and `sub_82BB1280`). Without the probe, same exe, logo_loop3: lock on, two sessions,
  frozen at round 2 both times, 0 lock timeouts; lock off, two sessions, frozen at round 2 both times.
  Earlier runs with lock AND probe survived (48 and 58 helper closes in logo_loop3/4), most likely because
  the probe changes the timing. So the constant upload is not the only write that must be excluded.
- **Test traps found today:**
  - logo_loop3 leaves the logo screens after about 6 rounds and still prints "ok" (it ended in the
    name keyboard). Longer "no freeze" results obtained with it or its predecessors, the 20 rounds of
    2026-11-09 included, may be overstated.
  - `logo_loop5.sh` (stable menus) does not freeze without any fix either (40 rounds): not a test.
  - Use `work/dev/i33_full.sh <tag> [args]`: one independent session, 6 rounds, screens to check. The
    unfixed game froze by round 2 in every session of today that reached the logos.
- **Next:** the whole ring must be exclusive, so the repaired handshake is the right direction. First
  log the wait depth, the busy flag and the render thread's place whenever a helper gives up after
  50 ms, to learn why it is not parked; then fix that and run `i33_full.sh`, probe off.

### 2026-12-27 (Rendu, evening) #33 offline: the title has its own device lock, and the logo code skips it

- `sub_82AA22E8` = take the device: RtlEnterCriticalSection on [0x838D85D8]+176, then D3D thread ownership
  (`sub_82BACB38`, device+11016). `sub_82AA2330` = release. The render loop `sub_82AB05D8` holds it while
  drawing and releases it only around its wait for the job threads (`sub_82B36298`).
- **Why the repaired handshake was slow** (open question of the entry above, from the same stack scans, read
  correctly this time): the render thread was not in `sub_82B36298` but in the next call, blocked in
  `sub_82AA22E8`. The helper's thread held the title's lock and waited for the render thread, which was
  waiting for that lock, until the helper's 50 ms ran out.
- **Why the logos freeze:** none of the 12 functions seen on the call chains of the logo helper calls takes that
  lock (the chains are cut at 10 frames, so a caller further up is not excluded). Other loading code
  does (`sub_8249B670`, `sub_8264F8B8`, about 40 callers).
- **New candidate** (`work/dev/i33m/render_wait_hook.cpp`, passes a syntax check, NOT built or run): drop the
  handshake; a helper call takes the title's critical section itself (recursive, bounded to 100 ms, logged),
  and the render thread, when it releases the lock, lets a waiting helper in first (at most 5 ms).
- Test: `i33_full.sh` with it on, 3 sessions of 6 rounds without a freeze; one session with it off, which
  must freeze by round 2; loading and match fps against 0.6.1; then Xenos. The log line "D3D ring lock"
  gives the number of calls that waited, the worst wait and the calls that gave up.

### 2026-12-27 (Rendu, night) #33: the title-lock candidate ran for the first time; promising, not proven

`work/dev/i33m/render_wait_hook.cpp`, native renderer, windowed. Three short slots, each cut by a loss of focus.

| Session | Fix | Loop | Rounds that ended on LOGO SCALING | Result |
|---|---|---|---|---|
| n1 | on | `logo_loop3` | 2 (then 4 rounds in other menus) | no freeze |
| q1, q2 | on | `logo_loop6` | 3 each | no freeze |
| qoff | **off** | `logo_loop6` | 3 | **no freeze either** |
| roff1 | **off** | `logo_loop3` | froze at round 2 | bad packet, same data as before |
| m1, n2, roff2 | - | - | stopped before a result | not counted |

- **`logo_loop6.sh` is not a freeze test:** the unfixed game survives it, so q1 and q2 prove nothing about the freeze.
  It checks the screen after every round, which adds a pause, and uses other key patterns from round 3; which of the
  two matters is not known. Only `logo_loop3.sh` counts (rounds 1 and 2; it leaves the logo screen at round 3).
- So the valid evidence is one session with the fix (no freeze) against one without (froze). Not enough to ship.
- **Speed is good:** 58-60 fps in every 5 s window of start-up, menus and logos (the repaired handshake: 16-20).
  About 600-1200 helper calls waited per session, 22 ms at worst, none gave up. One 3.3 fps window in n1
  matches the game window being moved.
- **Next:** `i33_auto3.sh <tag> [--wwe2k15_d3d_ring_lock=false]` (checks the screens up to the logos, then
  `logo_loop3.sh 3`): two more sessions with the fix, one more without; then 1v1 fps against 0.6.1, then Xenos.
  The candidate is not in the tree; the exes were rebuilt from HEAD.

### 2026-12-27 (Rendu, 17:00 slot) #33: the title lock stops the freeze, but the match loads about 10 s slower

Same candidate (`work/dev/i33m`), `i33_auto3.sh` (= `logo_loop3.sh 3`, two logo rounds that count) and `i33_match2.sh`.

| Renderer | Fix on | Fix off |
|---|---|---|
| Native, logos | n1, s1, s2: 3 sessions, no freeze | roff1 froze at round 2, soff at round 1 |
| Xenos, logos | x1: no freeze | xoff: no freeze either, so this says nothing about the fix on Xenos |
| Native, 1v1 in the ring | 60.0 fps, worst gap 29.7 ms (mon2) | not measured in the same phase |

- **Cost:** from the last key of the match set-up to the entrance load, about 25 s with the fix (mon, mon2) against
  14 s without (moff). The other phases take the same time. "Off" here is the hook switched off, not the 0.6.1 exe.
- **Likely cause (not measured directly):** in that phase of mon about 530 helper calls waited; at up to about 18 ms
  each (one frame, the render thread lets one helper in per release) that is close to 10 s.
- One wait of 99.6 ms in s2, before the logos: the limit is 100 ms, after which the helper goes on unprotected.
  A slower PC may pass it; watch "without the lock" in the logs.
- **Not committed.** Next candidate `work/dev/i33n/render_wait_hook.cpp` (compiles, NOT run): the render thread stays
  out until the helpers pause for 0.5 ms (at most 5 ms per release), and the log gives the total time waited.
- **To run on i33n:** `i33_match2.sh` on and off (loading time and fps), then `i33_auto3.sh` 3 sessions on, 1 off,
  1 on Xenos. The freeze result above is for i33m and does not carry over.

### 2026-12-27 (Rendu, 17:40 slot) #33: variant i33n loads at normal speed; freeze test only started

`work/dev/i33n/render_wait_hook.cpp`, native renderer. Seconds from the last set-up key (`loadtime.py`):

| Run | Entrance load | Ring load | Helper calls that waited |
|---|---|---|---|
| i33n on (v1) | 17 | 163 | 98, 0.9 s in total |
| hook off (moff) | 16 | 164 | - |
| i33m on (mon, mon2) | 29, 26 | 175, 172 | about 1000 |

- 1v1 in the ring with i33n: 60.0 fps, worst gap 29.2 ms.
- Logos with i33n: v2, two valid rounds, no freeze. **One session only.** The control without the fix was stopped by
  a loss of focus at 17:56 (the Claude app was in front), so nothing after it ran.
- **Left to run on i33n:** 2 sessions on, 1 off (`i33_auto3.sh`), 1 on Xenos, and `i33_match2.sh` off for the fps in
  the ring. Not committed; the exes were rebuilt from HEAD.

### 2026-12-27 (Rendu, 18:00 slot) #33: fixed on the native renderer (variant i33n committed)

`port/src/render_wait_hook.cpp`, cvar `wwe2k15_d3d_ring_lock` (on by default): a helper call takes the title's own
device lock, and the render thread lets waiting helpers through in batches. It replaces the old handshake.

| Test (`i33_auto3.sh`, `i33_match2.sh`) | On | Off |
|---|---|---|
| Native, logos (rounds 1-2 count) | v2, v3, v4: no freeze | voff froze at round 2 (earlier today: roff1, soff) |
| Xenos, logos | vx: no freeze | xoff: no freeze, so Xenos proves nothing either way |
| Set-up key to entrance load | 17 s (v1) | 16 s (moff), 22 s (vmoff) |
| 1v1 in the ring | 60.0 fps, worst gap 29.2 ms | 60.0 fps, worst gap 40.5 ms |

- Waits per session: 0.4-0.9 s in total, 18.2 ms at worst; no call went on without the lock.
- **Not tested:** the exact 0.6.1 exe side by side ("off" is this build with the hook off), few-core PCs, 6-man and
  Chamber loading, a long stay in the championship editor. In a player's log, "without the device lock" means a
  wait passed 100 ms and that call was not protected.
- **Test tools (work/dev, not in Git):** `i33_auto3.sh`, `i33_match2.sh`, `loadtime.py`, `fgwatch.ps1` (which
  program takes the foreground, and when). No focus was lost during a session in this slot.

## 2026-12-27 (Mods) custom music: built and tried in game (leaving the editor not re-tested yet)

- `rexglue-sdk-xmp-music.patch` applied to the SDK; `build.ps1 -Sdk` built everything (both exes), launcher and
  showcase work included, without any fix.
- The game enumerated the `music\` folder ("XMP: 2 user playlist(s)") but its entrance music list (142 lines,
  loaded from its data) has no line for the playlists, although the code handles music id 9998 as "user playlist".
  `port/src/custom_music.cpp` adds USER PLAYLIST after NONE when a music screen opens and a playlist exists.
- Seen working (Create an Entrance, Adrian Neville, one mp3 and one wav): USER PLAYLIST, the game's own message
  (30155), the CUSTOM SOUNDTRACK screen with both files, preview and full entrance preview playing the mp3
  (loudness levelled), USER PLAYLIST shown as the entrance music, entrance saved (test profile).
- Freeze found: after accepting the entrance the game looped for ever in the list's destructor (`sub_82270840`
  walks the count stored before a new[] array; the longer copy has none). Fixed by putting the game's array back
  before the destructor runs. **Built, not re-tested** (the user took the PC back).
- Still to test: accept an entrance and leave the editor, a match with that superstar (entrance, victory scene,
  game sound afterwards, `rexglue-sdk-audio-flow.patch` from WWE '12 only if a load freeze shows), listening to
  it (all runs were muted). Then package/README lines and a launcher page. Possible polish: the game's message
  speaks of the Xbox Dashboard (string 30155, `text_hook.cpp`).
- Note for tests: in the entrance editor the menus drop 150 ms key holds; use 250 ms.

## 2026-12-29 (Perf) F, skip intros: the boot screens found and shortened (coded, syntax-checked, NOT built or run)
There is no boot movie to skip: the only movie is `movies\wwe15logo_title.bk2` (title background), and the waits are
two screens with a fixed countdown. Found offline in the generated code and the memory snapshot:
- The game runs a table of scenes at `0x835B3DC0` (16 bytes: create function, next, other next, check), current
  scene id at `0x838CDD84`, driven by `CStartupCtrlSequence::update` (`sub_82746CA0`). Boot goes 0, 1, 3, 4, 5.
- Scene 3, legal screen (`LGAL`, class vtable `0x8202F838`): countdown at +120 = 300 frames, `sub_8276EE28`.
- Scene 4, startup screen (vtable `0x8202F7D8`): countdown at +128 = 7 x 60 frames, `sub_8276E7F0`; +132 is its
  loading step (3 = done), and in the console code the countdown can end while the step is still 2.
- `port/src/skip_intro.cpp` (cvar `wwe2k15_skip_intro`, default true) cuts each countdown to one frame, the second
  only when the step says done. Expected gain: up to about 5 s + 7 s, less when loading takes longer.
- To check in the PC slot: log lines "[boot] ... frames skipped", screenshots every 2 s from launch with the cvar on
  and off, DLC still listed (the startup screen reads `info\catalog.dlc`), the save still loads.

## 2026-12-29 (Perf) Native CPU skinning candidate: studied offline, recommendation = not before the PGO measure
- Skinning loops: `sub_82477F80`, `sub_824780C0`, `sub_824782E0`, `sub_82478590` (1 to 4 bone matrices per vertex:
  5/10/15/20 `vmaddfp`, 80-205 instructions each, one caller each, 28-byte vertex records, 64-byte matrices; each
  vertex ends with one call to the half-float pack for its UVs). `sub_824789E0` / `sub_82479010` are the set-up
  functions around them (GPU buffers, no vector maths): keep them as they are.
- Half-float pack `sub_82B0F440` (f1, f2 -> two halves at r3): a leaf called from 8 places. The recompiled code
  converts 4 lanes with scalar float tests although 2 are used. A native version is a pure function, so it can be
  proven identical offline by running all 2^32 inputs against the recompiled formula (truncation, not rounding;
  NaN and > 65504 give 0x7FFF). Leftovers to keep or prove unused: stack words r1-16..r1-4, r8, r9, v63.
- Weight: in the 2026-10-30 flat profile the pack was about 3.6 % of busy samples and the loops 3-4 % together,
  i.e. an expected gain of about 1-2 % of one core in a 1v1, more with 6+ wrestlers.
- Order if taken up: (1) PGO first, it optimises these functions with no code change, then re-profile (sampler.ps1
  on a 6-man); (2) the pack, only with the exhaustive offline test; (3) the loops, only if still hot, checked by
  comparing output memory with the recompiled function on real matches (dot products must match bit for bit:
  `vmaddfp` is emulated with its own rounding and flush-to-zero).

## 2026-12-29 (Rendu) H, 21:9 on the native renderer: coded behind `wwe2k15_widescreen` (default false), syntax-checked, NOT built or run

Port of WWE '12 PC's wide screen (its commits 1ec0082 and a11e428, itself after Kaiko's SvR 2011 `native_widescreen`; credit in
THIRD_PARTY.md). New file `native/wwe2k15_widescreen.cpp` (picked up by the native glob, so the next `build.ps1` lets CMake
regenerate); changes in `svr_resources`, `reblue/gpu/draw.cpp`, `hooks/draw.cpp`, `hooks/device.cpp`, `present.cpp`.
Native renderer only: `wwe2k15.exe` (Xenos) does not change.

- **Camera:** six functions read the 16:9 constant 0x820263A0 (scan of the generated code): `sub_82AAE060` (projection),
  `sub_827527C0`, `sub_82757148`, `sub_827574B0`, `sub_82756B90`, `sub_826C6AC8`. While a 3D scene is drawn it holds the screen's
  aspect. What `sub_82756B90` does with it was not read in detail.
- **Trap, not in '12:** `sub_82B45118` and `sub_826C6AC8` build view volumes with tan(half angle * aspect), not tan(half angle) *
  aspect. Past 90 degrees that turns over (half vertical angle above 38 degrees at 21:9, 25 at 32:9). `sub_82B45118` now gets the
  aspect that gives the 16:9 volume's width times the widening. `sub_826C6AC8` reads the constant itself: it is changed for that
  call only near the limit (or the camera's angle on 16:10). Another thread may read the changed value meanwhile (known, small).
- **When:** the 320x736 / 640x736 scene surface (drawn at 1280x736) marks a 3D scene. The creation editors use it too, so they
  should become wide as well: to look at. 2D menus and loading screens stay 16:9.
- **Shape per frame:** decided once per frame in `SvrOnFrame`, unlike '12, so the full-screen targets never change in mid-frame.
- **HUD:** pixel-position quads without depth test go to the 16:9 middle, and so does their scissor (2K15's HUD uses scissor
  rectangles; '12 did not need it). A quad reaching both sides (fades, bars) fills the width.
- **Off:** shape 1:1, the constant's page is not touched, the three camera hooks pass through. From reading the code, not from a run.

**To test (needs the PC and a full build):** first with the option off (same picture and fps as before). Then on, with a 21:9 window:
1v1 (things popping at the sides, arena and crowd edges, shadows, names over wrestlers), entrance, replay, pause menu, HUD,
videos, back to the menus, creation editors, then 32:9 and 16:10, and fps against 16:9 (about 1.3x the pixels at 21:9).

## 2026-12-29 (Showcase/Gameplay) Free match rules, same superstar twice, Rumble arena: coded, syntax-checked, NOT built or run

All three are in `port/src/match_rules.cpp`, off by default.

- `wwe2k15_free_match_rules`: Match Creator is in 2K15 (button on the match-up screen; refused when
  `sub_82897FC8` says so, probably online / Universe). Its rules page (10 rows) and win condition page
  (11 rows) grey rows from a per-row permission. The cvar opens the rows of `wwe2k15_free_rules_mask`
  (0x28) and `wwe2k15_free_win_mask` (0x38). Row names are inferred from WWE '12 (same row counts).
- `wwe2k15_same_superstar_twice`: "taken" = `sub_828957B8` finds another confirmed slot; answered -1
  to the four character-select callers only.
- `wwe2k15_rumble_arena_select`: `sub_82A02680` clears the match-up word +3824 (arena allowed) for
  match category 5; the hook sets it again.

To check in game (with `wwe2k15_match_rules_probe=true`): the Match Creator button opens the two pages;
row names and permissions per match type; a match with each opened rule ends; the same superstar can be
confirmed twice (the list may still show it greyed) and the match loads with both; a Royal Rumble opens
the arena list and loads the chosen one.

For the launcher: `features::kUnrestrictedMatchesCvar` can name `wwe2k15_free_match_rules` once tested.

## 2026-12-29 (Mods) Mod Maker archive code checked against the game files

`port/tools/dev/modmaker_check.cpp` (console, game folder read only, build command in its header): 370 archives, 367
opened (the 3 others are `dlc_mot0N.pac`, an EPK8 with nothing the reader takes), 337 XCTD. Every table rewrites
identically and every XCTD file survives the stored form. In depth on `menu\menu.pac`, `cab\CAB.pac`, `bg\bgEtc.pac`,
`game2dHD.pac`, `ch\chCommon.pac`, `edit\casThumb.pac`: all their textures decode; a `.svrmod` with 3 replaced pictures
reads back, installs and deploys with the launcher's code, changes only those entries, keeps every top-level place and
size, and switching it off removes the built archive.

Fixed on the way: rebuilt `ZLIB` entries and compressed containers inside an entry were written stored, so most
replacements in `menu.pac` and `casThumb.pac` were refused as too big. `modmaker/zlib_like.h` packs them again (checked
with another zlib; as small as the game's level 9). A picture that compresses much worse than the original can still be
refused (in-place rule).

Added the same day: the window's Superstar page (`modmaker/media.h`, `superstar_page.h`): portraits, grid icon, crowd
signs, entrance video; `.svrmod` can now carry whole `movies/*.bk2` files. `modmaker_check ... --media 139` passes
(change, save, install, deploy, read back, switch off). Where 2K15 keeps these: MOD_MAKER_PLAN.md.

Not proven: that the game reads our stored XCTD form (the files get bigger on disk, up to 4x for `CAB.pac`), and any of
this in game.

## (Launcher) Keyboard player stuck on a name field (binds all letters)

While the letter grid is open the typing keys are swallowed, so with A=V, B=B, Start=N nothing could confirm or
leave. Now Enter = Start and Escape = B there whatever the binds: the key listener sets the SDK cvar
`mnk_text_entry` at each Enter / Escape press (new patch `rexglue-sdk-mnk-text-entry.patch`, applies after the
modifier one; needs `build.ps1 -Sdk`). Hint on the launcher's CONTROLS page. To check in game: Enter confirms and
Escape leaves the grid (Create a Team name, CAW name).

## (Launcher) Mouse in the game menus, simple version (roadmap item B)

Left click = A, right click = B, wheel = D-pad up / down, off by default (launcher CONTROLS page, `mnk_menu_mouse`).
SDK patch `rexglue-sdk-mnk-text-entry2-menu-mouse.patch` (after mnk-text-entry): the mnk device also exists with
only the mouse on (no keyboard keys then); each wheel notch is a 70 ms press. No pointer: nothing is aimed at.
Not built or tested. To check: with a pad and the mouse both on player one; the click that gives the window focus
may count as A.

## 2026-12-29 (Rendu) I, more than 60 fps: study closed, NOT coded, the game's logic cannot step faster than 60

Offline, from the generated code (81,729 functions scanned; a light scan, so counts are approximate). Nothing built or run.

- **The blocker:** the timing struct's frame step (0x838DC7A8 +60) is 1.0 at 60 fps, 2.0 at 30, 1.2 at 50. About 35 functions
  turn it into a whole number (`fctiwz`) before using it. Above 60 fps the step is below 1, so the whole number is 0, at 120 as
  well as at 75 or 90. 24 of them were read: 17 plainly add it to, or take it from, a stored counter, for example:
  - `sub_8256E2D0`: counter += step, then waits for it to reach 300;
  - `sub_8256E7F0`: countdown -= step, acts when it reaches 0;
  - also `sub_8239E4A8`, `sub_823E9E50`, `sub_825BB4C0`, `sub_826B0C60`, `sub_83366820`.
  With a step of 0 these counters never move: waits that never end, so scenes or matches stuck, not just a wrong speed. Which
  feature each one belongs to was not identified, nor was any of this seen in game.
- 10 more functions do the same with the seconds per frame (+32); not read.
- The rest of the old doubts still hold: code that counts frames without the struct (amount unknown), `SetFrameRate` knowing only
  25/30/50/60, places that test the fps for 25 / 30 / 50 only, the 60 Hz emulated vblank, twice the CPU for the logic.
- The earlier 30 fps test (2026-11-23), a rate the game knows, already crashed after the title screen.
- **Why not patch them:** each function needs its own fraction carried from frame to frame, and the uncounted whole-frame code
  would still have to be found and tested over every mode. No off-by-default switch either: a stuck Universe or career scene
  can cost a player progress, and the `wwe2k15_fps_test` run proposed on 2026-12-27 would only show what is explained here.
- **What could work, after 1.0:** logic at 60, extra pictures drawn in between by the native renderer from the previous and current
  positions of camera and objects. No risk for speed or saves, but it needs matching draws across frames, skinned bones, camera cuts,
  particles and the HUD left alone, and it shows the game about one 60 fps frame (17 ms) later. A project of its own.
- Recommendation: take I out of 1.0. 60 fps stays the ceiling.

## 2026-12-29 (Perf) PGO slot procedure ready; native half-float pack coded (off); recompiler drops a sign
**PGO, one slot (about 1 h 30), window in front:** `bash port/tools/dev/pgo_slot.sh base`, then `train`, `use`,
`final` (`final` is mandatory: it restores the normal build; run it also after a failure). `base` and `use` print the
[perf] lines and per-thread CPU of a 4-way on 2 cores. Separate profile, muted. Not run yet.

**`wwe2k15_fast_half_pack` (default false):** `port/src/half_pack_hook.cpp` replaces `sub_82B0F440` natively.
`tools/dev/half_pack_test.cpp` compares it with the recompiler's formula on all 2^32 inputs (run by `pgo_slot.sh
base`). `pgo_slot.sh fast` measures it; the expected 1-2 % of a core is below the run-to-run noise. Syntax-checked
only.

**Finding (for Rendu / Main): the recompiled code loses a minus sign.** rexglue's `build_vpkd3d128`
(src/codegen/builders/vector.cpp, FLOAT16 cases 3 and 5) writes the destination half and then reads the sign from the
source register; when both are the same register, the first element's sign is gone. This image has 4 such
instructions, in the packing helpers `sub_82B0F440` (2 values, 8 calls, CPU skinning UVs among them),
`sub_82B0F470`, `sub_82B0F4B0`, `sub_82B0F500` (1 call each): a negative first value comes out positive, on both
renderers. Found by reading the code; no visual bug has been tied to it. The half-pack cvar corrects
`sub_82B0F440` only. The full fix is in the SDK code generator (read the source into a temporary before writing),
then a code regeneration.

## 2026-12-29 (Rendu) Recompiler drops the first sign in vpkd3d128: SDK patch ready, code NOT regenerated yet

- **Confirmed** (Perf's finding above): with the same source and destination register, `build_vpkd3d128` stored each half in the
  destination, then read the next bits from the register it had just changed. Correct with two different registers.
- **Who is affected in this image:** 4 instructions, all `vpkd3d128 v63,v63,5,2,2`, in `sub_82B0F440`, `sub_82B0F470`,
  `sub_82B0F4B0`, `sub_82B0F500`: only the first value's sign is lost. The 25 other `vpkd3d128` use two registers and are right.
  `vupkd3d128` (297) is safe, same register included. A scan of all 15,672 vector instructions that reuse their destination and take
  several lines of C++ (reads of bytes already overwritten) finds these 4 and nothing else. It cannot see mistakes of another kind.
- **Fix:** `port/patches/rexglue-sdk-vpkd3d128-same-register.patch` gathers the result in the temporary and stores it at the end, for
  the 2 and 4 half-float forms and the 4-short form (wrong too at other positions, not used by this game), plus two
  instruction tests for the SDK's own test suite (that suite was not run).
- **Proof, outside the tree** (`work/dev/vpkd`): the generator's real function, before and after, for every form and position, 4 million
  inputs each: new = right everywhere, unchanged for different registers; old = first sign lost in the game's form. The patch
  applies after all the others.
- **Not known:** what players see of it. No visual bug has been tied to it; look at mirrored or negative UVs on skinned models.

**To put it in (needs a slot), in this order:**
1. `git -C C:/Dev/rexglue-sdk apply <port/patches/rexglue-sdk-vpkd3d128-same-register.patch>` (not applied to the shared SDK yet).
2. **Delete `port/generated/default/codegen.stamp`.** The generator compares only its inputs and the SDK version number, not its own
   code: without this it says "up to date" and the fix silently does nothing.
3. `build.ps1 -Sdk`. 11 generated files hold the changed instructions and get rewritten (plus any that `patch_codegen.py` repairs);
   the others keep their dates, so it is not a full rebuild. If it stops on "precompiled header ... has been modified", run it again.
4. Check: `grep -A12 "vpkd3d128 v63,v63" port/generated/default/wwe2k15_recomp.139.cpp` must show `vTemp.u16[7]`, not
   `ctx.v63.u16[7]`. Then a match on both renderers.
Do it before the PGO training, which should see the final code. The native half pack (`wwe2k15_fast_half_pack`) then gives the same
result as the recompiled one, sign included; its test copies the old formula and may need the new one.

## 2026-12-29 (Gameplay) Rest of the gameplay list: what is coded, what is not

Coded (`port/src/match_rules.cpp`, all off by default, syntax-checked, NOT built or run):
- Duplicates: `sub_82897570(match, slot)` (2 allowed, 1 refused, 0 no slot) also refused them; the hook
  asks again with the copies hidden (`wwe2k15_same_superstar_twice`, not for the random fill).
- `wwe2k15_womens_matches`: the same function refuses women by the match type's gender code (byte +68 / +69
  of the match descriptor; codes 0, 2, 3, 5, 6, 8, 11). With a woman in the first slot, women pass and men
  are refused. To check: CPU slots already filled with men, the match itself (ladder, cage, pods).
  The Royal Rumble does not go through this branch (list of allowed entrants built by the select screen):
  women's Rumble NOT covered, and the roster has too few women for 30 without duplicates.

Not coded:
- Match camera choice: the match camera is driven by `CameraAIDirectorThread` (`sub_824692E8` ->
  `sub_82469248`), animation data and Lua tables (`gGameCameraDefaultTbl`). No simple distance / height value
  found offline; needs a probe on the running game (several sessions, result uncertain). WWE '12 stopped at
  the same point (its `docs/camera.md`). The game keeps its CAMERA CUTS option.
- More AI sliders: the balancing screen (`sub_82A137C0`) has six values (six bytes of the save). A new slider
  would need new AI behaviour: not feasible. A finer range or a multiplier would need each value's use found.
- Royal Rumble surprise entrants: feasible in principle (replace CPU entrants with random superstars before
  the match loads), but the final entrant order has to be located on the running game first.
- Swap a wrestler during a match: loading another superstar mid-match is not feasible (models and movesets
  are loaded with the match). Switching which wrestler the player controls may be: needs an in-game probe.

## 2026-12-29 (Gameplay) Take control of another wrestler in the ring: coded, NOT built or run

User's request (via Main): the player takes another wrestler already in the match. `port/src/take_control.cpp`,
`wwe2k15_take_control` (off): F7, or BACK + right stick click (`wwe2k15_take_control_buttons`).
The game has the code for tag partners: `sub_82573008(wrestler)` (every frame) swaps the pad to the next
computer partner when pad action 38 is pressed. The hook runs it for any computer wrestler (type check
`sub_822C3D98` and action `sub_82575768(pad, 38)` forced, teams `+1496` levelled for the call, then put back).
To probe in game (`wwe2k15_take_control_probe`):
1. Pad words (wrestler `+3112`, `+54` held, `+88` pressed) use XInput bits; BACK / stick click free in a match.
2. Singles, then triple threat: the pad moves, the old wrestler is played by the computer, F7 again goes on.
3. Camera, player marker, HUD, pause menu after the switch.
4. Who wins / what Universe and Showcase record when the player moved to the other side.
5. Referee, managers, ladder, cage, Chamber, Rumble (eliminated wrestlers); two human players.
6. The game's own tag switch unchanged.

## 2027-01-01 (Main): first in-game tests of the 1.0 work

- Take control works in a 1v1, both ways (BACK: pad, or Tab/Z). Three fixes: the game's pad words never
  carry BACK (read at XInputGetState, sub_82B89DF8); the match entry byte of the computer wrestler
  (sub_827407E0(slot)+4) is 6 outside tag matches (set to 0 for the call); F7 removed (SDK achievements
  overlay). Method compared with the WWE '12 port, which swaps the pad itself instead.
- Same superstar twice: still refused when confirming the second pick in the grid, although
  sub_82897570 answers 2 with the copy hidden. Another check remains (sub_82795258 runs every frame).
  Stays off.
- DLC alternate attires (player report, Randy Orton '11 "MITB '11"): not reproduced; the attire loads in
  the match (native renderer). The character-select picture never changes with the attire.
- Both renderers: boot and 1v1 at 60 fps.
- 21:9 (`wwe2k15_widescreen`, native, 1680x720 window): match drawn wider without stretching, HUD in the
  16:9 middle.
- Free match rules: the row names of the two Match Rules pages match WWE '12's; in a 1v1 "Over the top
  rope" is greyed without the option and selectable with it. A match won by such a rule is not tried yet.
- Name field: typing, Enter confirms, Escape cancels (championship name). Mouse in the menus: left click,
  right click and wheel work (`mnk_menu_mouse`).
- Custom music: accepting the entrance and leaving the editor no longer freezes (the 12-27 fix confirmed).
  Still not tried: a match with that superstar, and listening to it.
- Royal Rumble arena select (`wwe2k15_rumble_arena_select`): does **not** work. The hook runs (match-up word
  +3824 reads 1) but the third button stays "Change Participants" (a 1v1 shows "Select Arena" there). The
  button is chosen somewhere else. Off by default, not in the launcher.
- Women's matches (`wwe2k15_womens_matches`): a Divas Hell in a Cell (AJ Lee vs Nikki Bella) plays fine, but
  the game allows it without the option too, so the option itself is **not proven**. A match type that refuses
  women has to be found first.
- Mod Maker, first run of the window: John Cena's portraits 1-2 and grid icon replaced with a test picture,
  installed with one button, seen on the character select screen, then removed from "Mes mods" (archives in
  `mods\pac` deleted, game folder untouched). Fixed: portrait 3 was cut off at 1280 px. Still open: a long list
  of changes pushes the page down and leaves little room for the pictures. Other pages not tried.
- PGO (`pgo_slot.sh`, native, 4-way on 2 cores, one run each): 60 fps both times; process CPU 110 % -> 99 % of a
  core, frame work about 8.7 -> 8.3 ms (one 115 ms hitch in the PGO run). Inside the +-15 % run-to-run noise:
  **no proven gain**, PGO not used in releases. Profile kept in `work\pgo`. Normal build restored.
