# Reference set (pinned 2026-12-11)

Every port, driver and record this project starts from. Commits verified with `git ls-remote` on 2026-12-11;
`script/check-refs.sh` re-checks them.

## Base

| Repo | Branch | Commit | Why |
|---|---|---|---|
| [oosexgang/hakios-xnu-kernel](https://github.com/oosexgang/hakios-xnu-kernel) | `mtk` | `a962798418fa1ebaa06554a69955803860907c6b` | XNU 8796 + MT6768 MediaTek port: loader, ramoops logging, MTK drivers |
| [hakios-device-zircon](https://github.com/MeowIce/hakios-device-zircon) | `main` | `1db5b6d00e583733426ae7863821b8cd55f0c74a` | this phone's device package (fork of duchamp's, same commit) |

## Device repositories (same SoC family / same part)

| Repo | Branch | Commit | Why |
|---|---|---|---|
| [TheFormidable/hakios-device-duchamp](https://github.com/TheFormidable/hakios-device-duchamp) | `main` | `1db5b6d00e583733426ae7863821b8cd55f0c74a` | MT6897 loader, header-v4 chainboot, probe tooling, GPU probes |
| [TheFormidable/hakios-xnu-duchamp](https://github.com/TheFormidable/hakios-xnu-duchamp) | `main` | `2b5834f7a1e17831ff50aa21c66886f445d1cf7c` | MTK UFS, MTK touch, **CSF GPU bring-up + Panthor user client** |
| [lky005/UniXNU-ruby](https://github.com/lky005/UniXNU-ruby) | `main` | `9f6dc15b3d52b26fb4436b060ff238e6a8c78da8` | catalog entry for MT6877 Ruby port |
| [lky005/ruby-ios-bringup](https://github.com/lky005/ruby-ios-bringup) | `main` | `b9f2080623518a8a5455ecd690eea8e87e902d4e` | **Goodix GT9916R** manual + touch probe + stock-LK chain + UFS read |
| [xiaomi-redmi-note-13p-zircon/android_kernel_xiaomi_zircon](https://github.com/xiaomi-redmi-note-13p-zircon/android_kernel_xiaomi_zircon) | `zircon-t-oss` | `b012af2b60820f7706ed17f08b993739494c7ea9` | this phone's OSS DT (addresses, panel, touch, PMIC) |
| [zircon-development/android_device_xiaomi_zircon](https://github.com/zircon-development/android_device_xiaomi_zircon) | `lineage-22.1` | `672870eb5f955936c2fc6914314e21821a19faa5` | boot header v4 layout, partition sizes |
| [btwmarcel/device_xiaomi_zircon](https://github.com/btwmarcel/device_xiaomi_zircon) | `24.0` | `d20149c12d5e36f728fb583372952411ee8ee272` | newer device tree (dtbo, HALs) |
| [mt6897-devs/device_xiaomi_duchamp](https://github.com/mt6897-devs/device_xiaomi_duchamp) | `lineage-24.0` | `c9d397ead2c64271ec8388138ccaaeae3e5cf289` | working LineageOS MTK boot layout |
| [mt6897-devs/android_kernel_device_modules_6.1](https://github.com/mt6897-devs/android_kernel_device_modules_6.1) | `lineage-23.2` | `12b6f0bb3beec651866b0f229ce330025a3ce31a` | vendor GPU/GPUEB/PMIC sources (addresses, sequences) |

## GPU / Metal

| Repo | Branch | Commit | Why |
|---|---|---|---|
| [oosexgang/hakios-xnu-kernel](https://github.com/oosexgang/hakios-xnu-kernel/tree/common/graphics/arcturus) | `common` | `e0a081abc507a8856b09576efbfb901dfc7497de` | Arcturus (MIT): Adreno A6xx/A7xx pass timing, draw-state reuse, IOSurface caching and shadow writeback |
| [open-mapple/mapple_gpu_mali](https://github.com/open-mapple/mapple_gpu_mali) | `main` | `f893fed9bd8ff26daf1a3303e42b96ac29335b8b` | Metal front end, AIR→NIR, Valhall compiler (GPL-3-or-later + 7(b)) |
| [open-mapple/mapple_loader](https://github.com/open-mapple/mapple_loader) | `main` | `c716e66bb5f742caed897a6b8751cd95e1b1fb00` | mtkloader dual-boot, bring-up probes (MIT) |
| [open-mapple/manifest](https://github.com/open-mapple/manifest) | `main` | `52602bca8c75bb569e113e365240a60fa6f589e2` | tree layout for the Mapple build |
| [open-mapple/xnu_kernel_mediatek_common](https://github.com/open-mapple/xnu_kernel_mediatek_common) | `main` | `9b1d659fda5e5e723fc5f6e8f79e0d9b43161a2c` | MTK common kernel (APSL/MIT) |
| [Ken-u/Mali](https://github.com/Ken-u/Mali) | `main` | `7167b67ccb20d6c8a29260c0bb1ee30d487617f5` | Mali-G610 CSF, MMU and Panthor-style IOKit interface on RK3588; board power sequence does not transfer (BSD-2-Clause-Patent) |
| [Ken-u/MaliMetal](https://github.com/Ken-u/MaliMetal) | `main` | `ed4d549635fe993e3a24c85a63727399521c3ef6` | G610 Metal-to-PanVK reference, not a direct Metal backend; see per-component licenses |
| [lizi600jin/hakios-xaga](https://github.com/lizi600jin/hakios-xaga) | `main` | `1df2b81b54458ecc7c2209aebec9f4d44ed6508d` | MT6895 G610 MC6 bring-up and Panthor interface; board power, firmware and IPC are not Zircon's (MIT/APSL and retained third-party terms) |
| [steelbrain/metal2vulkan](https://github.com/steelbrain/metal2vulkan) | MaliMetal pin | `720ef1ce9ae2a2068999a8675717418b9416283e` | Vulkan fallback only (GPL-2.0-or-later or LGPL-3.0-or-later) |

## Debug and tooling (reference only; machine-specific patches)

| Repo | Branch | Commit | Why |
|---|---|---|---|
| [akshaynexus/iOSPlus10](https://github.com/akshaynexus/iOSPlus10) | `main` | `146e889430bab755329dde7104cc0fa002f44bfb` | negroni bootlog/panic/USB pattern; `op10tool` |
| [akshaynexus/OneiOS](https://github.com/akshaynexus/OneiOS) | `main` | `1a84268f562c876a5c15e8d258a6b3441c472553` | hosted adb log path; `oneios-tool` crates |

## Working userland (read for what the daemons need; no code copied)

| Repo | Branch | Commit | Why |
|---|---|---|---|
| [tiann/iDroid](https://github.com/tiann/iDroid) | `main` | `bb5e85dde574eee6d9bfb25d044f6c4ae754efa7` | **unmodified iOS to the Home Screen on an arm64 Android phone, no root, no hypervisor**: `ikernel` answers every BSD/Mach/IOKit call, so it is the one reference that has a person looking at a Lockscreen and a Homescreen. Its `docs/architecture.md` names the userland's real requirements (personas, IOKit registry from the device tree, `SBDontLockEver`, panel link, backboardd owning the framebuffer). MIT. |

## UEFI (not a base; evidence of what MT6886 exposes)

| Repo | Branch | Commit | Why |
|---|---|---|---|
| [Project-Silicium/Mu-Silicium](https://github.com/Project-Silicium/Mu-Silicium) | `main` | `0ae47b9ee63aacc8bca7122e3572eecc284e92d6` | no MT6886 platform in the device list |
| [HAHA114514-sourc/BBKS18e-UEFI](https://github.com/HAHA114514-sourc/BBKS18e-UEFI) | `main` | `b55c1fbc9de9c2f5fe0d620de7db127ea2007c85` | vivo S18e (MT6886) UEFI: shell+display only |

## Local checkouts (ignored)

`refs/` holds shallow clones of the four most-used repositories. `script/check-refs.sh` verifies `REFS.md` against
GitHub and prints which rows drifted.
