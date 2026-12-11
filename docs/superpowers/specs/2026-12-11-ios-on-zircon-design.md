# iOS on Redmi Note 13 Pro+ (`zircon`, MT6886): design

**Status:** approved 2026-12-11 — base project, iOS target, and data policy chosen by the owner; this file records
the decisions and the evidence behind them.

## Intent

Run Apple's Darwin (XNU + an iOS user space) natively on the owner's Redmi Note 13 Pro+ 5G (`zircon`,
MediaTek Dimensity 7200-Ultra / MT6886, Mali-G610 MC4), without losing Android: slot A becomes the experiment, slot B
keeps booting HyperOS. The work follows the iOSOnAnd tracker's rules (only what a log, capture or pushed doc shows
counts as working).

## What the phone is (measured 2026-12-11, `23090RA98G`, HyperOS OS3.0.303.0.WNOMIXM, Android 16)

| | |
|---|---|
| SoC | MT6886 (Dimensity 7200-Ultra), `ro.soc.model=MT6886`, 2× A715 + 6× A510 per MediaTek's DT (DT labels them A78/A55) |
| GPU | Mali-G610 MC4, **CSF** (Panthor, not Panfrost); MFG OPP table up to 1.13 GHz |
| RAM | 7,538,620 kB MemTotal (8 GB), LPDDR5 |
| Storage | UFS 3.1, UFSHCI `0x112b0000`, 225 GB `/data` |
| Display | 1220×2712, CSOT `n16u_42_02_0a_dsc_vdo`, DSC **video** mode, 60/90/120 Hz |
| Touch | Goodix **GT9916R** (`goodix_ts`), SPI3 `0x11013000`, reset GPIO1, IRQ GPIO96, iovdd MT6368 3.0 V, 15 MHz |
| Wi-Fi/BT | MediaTek CONNSYS, `wifi@18000000`, connsys firmware partitions |
| Bootloader | **unlocked** (`fastboot getvar unlocked: yes`), current slot **b**, boot header **v4**, page 4096 |
| Recovery | `fastboot` reachable; **no** `fastboot boot`; slot B is the untouched boot path |
| Root | **none** (`ro.build.type=user`, no `su`, no `/data/adb`) |
| pstore | `/sys/fs/pstore` exists but is root-only; `pstore` partition `/dev/block/sdc24` |

## Constraints that shape the design

1. **No `fastboot boot` and no Mu-Silicium platform for MT6886.** The "run from RAM, flash nothing" UEFI route is out.
   The loader must live inside a boot image, so slot A is it.
2. **Slot A is expendable, slot B is not.** Android boots from `_b`; every write target defaults to `_a`.
3. **MTK boot image v4** (GKI): page 4096, kernel stream LZ4-legacy or gzip, header page carries `kernel_size` and a
   `signature_size` page. Duchamp's `tools/chainboot.py` already packs exactly this.
4. **LK gives no serial console.** The loader's only durable output is ramoops: console → `/sys/fs/pstore/console-ramoops-0`,
   pmsg zone → `/sys/fs/pstore/pmsg-ramoops-0`, both root-only (root arrives with Magisk in step 2).
5. **The GPU is CSF.** Metal on this phone needs the Panthor-shaped kernel interface from duchamp (`redwood_mtkgpu.c`,
   `hakios_Panthor.cpp`), not Open Mapple's Panfrost/JM path. Open Mapple's AIR→NIR front end is the reusable part.
6. **Linux can build XNU.** `xnu-deps/setup.sh` + theos (Linux cctools + iPhoneOS16.5 SDK); no Mac required.
7. **Nothing of Apple's or the vendor's is committed** — no IPSW, no firmware, no device dumps, no screenshots.

## Approaches considered

| | Approach | Outcome |
|---|---|---|
| A | **HackiOS MediaTek lineage** (fork `hakios-device-duchamp`, new `zircon` board) | **Chosen.** Only public code with MTK **CSF** GPU bring-up at matching register bases (`0x13000000`, GPUEB `0x13c00000`, MFG `0x13fbf000`, SPM `0x1c001000`), MTK UFS, and the LK chain this phone needs. |
| B | Open Mapple (mtkloader + Metal-on-Mali) | Rejected as base: its GPU path is Panfrost/JM (Valhall JM, not CSF). Its Metal front end and AIR→NIR translator stay as reference. |
| C | Mu-Silicium UEFI | Rejected: no MT6886 platform; the vivo S18e fork has display only, no keys/USB/UFS. Cannot be a base. |

## Decisions

- **Base repo:** fork of `TheFormidable/hakios-device-duchamp` → `MeowIce/hakios-device-zircon`; kernel base
  `oosexgang/hakios-xnu-kernel` branch `mtk` (`a962798`).
- **iOS target:** iOS 16.5 (20F66, iPhone X) — the line every MediaTek port actually boots; iOS 27 later, not now.
- **Data policy:** `xnusys` carved from `userdata` only after boot works; the owner re-confirms before that step.
- **Debug from the first image:** ramoops console+pmsg, watchdog-bounded runs, one marker in pmsg
  (`DARWIN-REDWOOD:BOOT-XNU`) so a bad image costs one power cycle.
- **One debug CLI:** `zircontool`, first commit, wrapping `oneios-tool`/`op10tool` crates rather than reimplementing.

## Approaches to the boot loop (the "how", decided)

1. **Chain-only image first** (mtkloader + Android's own kernel, no payload): proves the chain and the log road before
   XNU exists. `boot_a` only.
2. **Rooted slot A image**: Magisk-patched `boot_a` with the loader in front (duchamp's `build_flashed.py` shape), so
   pstore is readable from Android and one command asks for an XNU boot.
3. **XNU image**: payload `XNUP` appended; root = ramdisk (`md0`) first, HFS+ on flash later.

## Non-goals

- Apple activation, Apple ID, iCloud, App Store (no Secure Enclave; nothing forged).
- Cellular voice/data, camera capture, DRM.
- Anything that writes slot B.

## Success criteria

- Step 1: chain boots slot A, Android comes back, pstore log readable.
- Step 2: loader can start XNU on request and return to Android with the log.
- Step 3+: XNU reaches the lock screen; touch, display, storage, GPU tracked per area on the tracker with evidence.
