# Third-party components

This project's own code is under the **GPL-3.0** (see `LICENSE`), like WWE '12 PC
(https://github.com/iMrBurn/wwe12-pc), whose native renderer it reuses. The components below keep
their own licenses. No game data (XEX, disc files, extracted or converted shaders, generated code)
is included in this repository or in its releases.

| Component | Use | License |
|---|---|---|
| [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) | static recompilation, runtime, Xenos GPU emulation | BSD 3-Clause (derived from [Xenia](https://xenia.jp)) |
| [re:Blue](https://github.com/zolaware/reblue) | core of the native renderer (`port/src/reblue`) | BSD 3-Clause (`port/src/reblue/LICENSE.reblue`) |
| [plume](https://github.com/zolaware/plume) | Vulkan layer of the native renderer (built from `native-deps`, not vendored) | MIT |
| [XenosRecomp](https://github.com/hedge-dev/XenosRecomp) (re:Blue fork) | Xbox 360 shader to HLSL translator, built into `wwe2k15_native.exe` (converts the player's own shaders) | MIT (`port/third_party/licenses/XenosRecomp-LICENSE.md`) |
| [DirectX Shader Compiler](https://github.com/microsoft/DirectXShaderCompiler) | `dxcompiler.dll`, shipped beside `wwe2k15_native.exe`: HLSL to SPIR-V on the player's PC | University of Illinois/NCSA license (`port/third_party/licenses/DXC-LICENSE.txt`, third-party notices in `DXC-ThirdPartyNotices.txt`, both from the official repository and shipped with it) |
| smol-v, xxHash, fmt | SPIR-V packing, shader hashes, text formatting (XenosRecomp's copies) | MIT, BSD 2-Clause, MIT (`port/third_party/licenses`) |
| zstd (`port/third_party/reblue_thirdparty/zstd`) | shader cache decompression | BSD 3-Clause / GPL-2.0 dual |
| Kaiko's SvR 2011 PC port ([wwe-svr2011-pc](https://github.com/KaikoClanworth1/wwe-svr2011-pc)), Mod Maker `svrfmt/` readers, taken through WWE '12 PC | `port/src/modmaker` (game archive formats; Mod Maker and launcher) | MIT (`port/third_party/licenses/SvR2011-ModMaker-Kaiko-MIT.txt`) |
| Kaiko's SvR 2011 PC port, PS2 tools (`ps2_char.py`, `ps2_records.py`, disc list), taken through WWE '12 PC's C++ `ps2_star.h` | Mod Maker: PS2 superstars' names and pictures (`port/src/modmaker/ps2_disc.h`) | MIT, Copyright (c) 2026 KaikoClanworth1 and the SvR 2011 PC port contributors (same licence text) |
| libmspack LZX reader (the SDK's copy) | Mod Maker and launcher: reads the XCTD-compressed archives | LGPL 2.1 |
| Licenses in `port/third_party/licenses` | disruptorplus, renderdoc_app (re:Blue dependencies) | see the files |

Projects the native renderer comes from:

- WWE '12 PC by iMrBurn (GPL-3.0): `port/src/reblue` and `port/src/native` (svr_* glue) are its
  native renderer, with WWE 2K15 changes (D3D addresses, device layout, Resolve entry point).
- nefariousjosiah's SvR 2008/2009/2010 ports (GPL-3.0): the native renderer WWE '12 PC is based on.
- Kaiko's SvR 2011 PC port ([wwe-svr2011-pc](https://github.com/KaikoClanworth1/wwe-svr2011-pc), MIT), with written
  permission: the wide-screen camera and HUD method (`native_widescreen`), adapted through WWE '12 PC
  (`port/src/native/wwe2k15_widescreen.cpp`, `svr_resources.cpp`, `reblue/gpu/hooks/draw.cpp`).
- Jarrod's WWE 2K14 PC port ([wwe2k14-recomp](https://github.com/Jarrodfeng/wwe2k14-recomp), BSD-3-Clause):
  idea only, no code copied: the job hand-off ordering fix for PCs with few CPU threads
  (`port/src/job_dispatch_fix.cpp`).
