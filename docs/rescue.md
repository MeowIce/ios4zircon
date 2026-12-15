# Rescue path

Proven 2026-12-11, before anything is written.

| Step | Command | Observed |
|---|---|---|
| Fastboot is reachable from Android | `adb reboot bootloader` | `fastboot devices` lists the phone (serial read at run time) |
| It is ours and unlocked | `fastboot getvar product`, `unlocked`, `current-slot` | `zircon`, `yes`, `b` |
| Android comes back | `fastboot reboot` | `sys.boot_completed=1`, slot `_b` |

## Live recheck (2026-12-15)

- Android reported `ro.boot.slot_suffix=_a`.
- `adb -s "$SERIAL" reboot bootloader` reached LK fastboot; fastboot reported `product=zircon`,
  `current-slot=a`, `unlocked=yes`, and `slot-count=2`.
- Exact 64 MiB `boot_a` backup: `%LOCALAPPDATA%\ios2zircon\rescue\boot_a-pre-ufs-core7.img`.
  SHA-256: `403befa140bcfd1fb5fd2cd7bc5c3dbb39355c6fb5749b217861176c543bfd99`.
- Backup is the existing custom test image, not stock. Slot B was neither read nor written in this recheck.
- Treat the 2026-12-11 slot-B observation as historical; query the live slot before every flash.
- Flashed `boot_a` with the verified core7 image (SHA-256
  `06ffa622a6569a126bd273670c0c5f87267df09b748c44f25187ac2a069fce0c`); Android returned with
  `sys.boot_completed=1`.
- The one-shot XNU request was absent, so this run never entered XNU; the pre-flash backup restores
  the previous custom test image.



## Limits

- **No `fastboot boot`** on this phone: a custom image must be flashed (slot A), never booted from RAM.
- **No fastbootd guarantee**: recovery resources live in `vendor_boot`, and fastbootd's availability is untested here.
  Until it is shown, treat "bad `boot_a`" as "LK fastboot only".
- **BROM is gated** (SLA), so `mtkclient` is not a rescue on this unit: do not plan around it.
- Key combos are the only way back if LK stops reading USB: power+volume-down for fastboot, power+volume-up for
  recovery. Confirm both while slot B still boots.

## Rollback (once a loader is on slot A)

```sh
fastboot --set-active=b          # boot HyperOS from the untouched slot
fastboot flash boot_a stock-boot-a.img   # restore the stock slot A image (backup kept outside the repo)
```

The 2026-12-15 pre-flash backup above is the verified rollback image for this run; it is outside the repo.
