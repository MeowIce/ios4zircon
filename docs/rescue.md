# Rescue path

Proven 2026-12-11, before anything is written.

| Step | Command | Observed |
|---|---|---|
| Fastboot is reachable from Android | `adb reboot bootloader` | `fastboot devices` lists the phone (serial read at run time) |
| It is ours and unlocked | `fastboot getvar product`, `unlocked`, `current-slot` | `zircon`, `yes`, `b` |
| Android comes back | `fastboot reboot` | `sys.boot_completed=1`, slot `_b` |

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

The stock `boot_a` backup is taken before the first loader flash and never committed.
