# Chain-only boot on slot A — 2026-12-11

First image this port boots: `mtkloader` in front of Android's own kernel, packed into a header-v4 image for
`boot_a`. No XNU payload. Proves the chain, the marker road and the log road.

## What was flashed

| | |
|---|---|
| Image | `.work/chain-only-boot_a.img`, 67,108,864 B (the whole partition) |
| sha256 | `157e971115b7192f1f44494b349e9258c2cef6e1d942671a806d192ec0e39000` |
| Built from | stock `boot.img` of `OS3.0.303.0.WNOMIXM` + `mtkloader.bin` (54,792 B), LZ4-legacy kernel |
| Command | `fastboot flash boot_a .work/chain-only-boot_a.img` |
| Slot state before | `current-slot: a`; `boot_a`/`vendor_boot_a` stock, `init_boot_a` SukiSU (root) |

## Evidence

`/sys/fs/pstore/console-ramoops-0` after the boot (31 bytes, written by the loader, not by the kernel):

```
boot: Android
starting Android
```

Followed by: `sys.boot_completed=1`, `ro.boot.slot_suffix=_a`, touch and display normal under HyperOS.

That is the loader running from `boot_a`, its own console reaching pstore, and Android started from the chained
stock kernel. The log road works.

## Values this run fixed (all measured, not guessed)

| What | Value | Where read |
|---|---|---|
| ramoops | mem `0x48090000`, size `0xe0000`, console `0x40000`, pmsg `0x10000` | `/sys/module/ramoops/parameters/*` |
| ramoops zones | console `0x48090000`, pmsg `0x480d0000` | ditto, Android `fs/pstore/ram.c` order |
| LK framebuffer | `0xfd91f000`, size `0x26e0000`, panel `n16u_42_02_0a_dsc_vdo_lcm_drv` | `/proc/device-tree/chosen/atag,videolfb` |
| DTB | `0x47c80000` | `/proc/iomem` shows `47c80000-47cd5fff reserved` |
| DRAM | `0x40000000` up, 8 GB, fragmented (see `/proc/iomem`) | `/proc/iomem` |

`platform.h` was corrected from duchamp's fallbacks to these values before the image was built.

## Not proven yet

- The loader's screen text: `FONT=blank` was used for this build, so the panel output was empty by design. pstore
  carried the log instead.
- The XNU side of the marker (`DARWIN-REDWOOD:BOOT-XNU` in pmsg): the loader would take it and then find no
  payload. Not exercised.
