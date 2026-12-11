# Device as measured, 2026-12-11

Read with `adb` from the phone the owner plugged in (the phone (serial read at run time)), plus `fastboot getvar` from the
bootloader. Nothing here is inferred.

| | |
|---|---|
| Model | `23090RA98G` (`ro.product.model`, fastboot `product: zircon`) |
| Codename | `zircon` (`ro.product.device`) |
| SoC | `MT6886` (`ro.soc.model`), manufacturer `Mediatek`, board `mt6886` |
| Build | Android 16, `OS3.0.303.0.WNOMIXM`, `user` |
| Kernel | `5.15.194-android13-8-00038-g853eb7b6b965-ab15936612`, `Fri Jul 24 14:10:46 UTC 2026` |
| ABI | `arm64-v8a` |
| RAM | `MemTotal: 7538620 kB` |
| Data | `/data` 225 GB, 15 GB used |
| Display | 1220×2712, modes 60/90/120/30 Hz, default 120 |
| Touch | `goodix_ts`, X 0..1219.938, Y 0..2711.938 |
| Bootloader | `unlocked: yes`, verifiedbootstate `orange`, `vbmeta.device_state=unlocked`, verity `enforcing` |
| Slot | current `_b` (`ro.boot.slot_suffix=_b`, `fastboot getvar current-slot: b`) |
| Root | none: no `su`, `/data/adb` absent |
| pstore | `/sys/fs/pstore` present, root-only; partition `/dev/block/by-name/pstore` = `/dev/block/sdc24` |
| fastboot | `fastboot 37.0.1`; `getvar product`, `current-slot`, `unlocked` all answer; **no `fastboot boot`** |

## Partition targets (by-name)

`boot_a` `sdc43`, `boot_b` `sdc74`, `init_boot_a` `sdc45`, `vendor_boot_a` `sdc44`, `dtbo_a` `sdc46`,
`vbmeta_a` `sdc8`, `pstore` `sdc24`, `userdata` `sdc93`, `super` `sdc83`, `lk_a`/`lk_b` present.

Sizes are not readable without root (`/sys/class/block/*/size` → permission denied); LineageOS `BoardConfig.mk` for
`zircon` gives `BOARD_BOOTIMAGE_PARTITION_SIZE := 67108864` (64 MiB), `dtbo`/`init_boot` 8 MiB,
`vendor_boot` 64 MiB, header version 4, page 4096.

## What this forces

- Every write goes to slot A; slot B is the untouched boot path.
- Boot image is header v4 → the packer must be duchamp's (`tools/chainboot.py`), not the MT6768 v2 one.
- pstore is unreadable until Magisk is installed, so the loader's log is only usable from Task 6 on.
