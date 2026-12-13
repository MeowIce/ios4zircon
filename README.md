<img width="1920" height="1173" alt="ios4zircon" src="https://github.com/user-attachments/assets/0b7f2484-7e79-4269-a7db-246ffeaca681" />

XNU (Darwin, iOS 16.5 user space) on the Mediatek **MT6886** (Dimensity 7200-Ultra), Mali-G610 MC4, with Android kept
on slot B.

- Design: [`docs/superpowers/specs/2026-12-11-ios-on-zircon-design.md`](docs/superpowers/specs/2026-12-11-ios-on-zircon-design.md)
- Plan: [`docs/superpowers/plans/2026-12-11-ios-on-zircon.md`](docs/superpowers/plans/2026-12-11-ios-on-zircon.md)
- Reference set: [`REFS.md`](REFS.md)
- Debug entry point: `tools/zircontool` (`cargo run -- boot-log`)

Slot A is the experiment; slot B stays HyperOS. No Apple or vendor files are kept here: no IPSW, no firmware, no device
dumps.

## Status

XNU boots on the phone and reaches the iOS user space. `launchd` is PID 1, it spawns system jobs, and SpringBoard maps
its 841 shared-cache images and works through its `+load` chain. **The lock screen is not reached.**

| Area | State | Evidence |
|---|---|---|
| Device read (model, codename, SoC, slot, lock state) | done | `docs/bringup/device.md` |
| Debug tool (`zircontool boot-log`) | done (host) | `cargo test` in `tools/zircontool` |
| Loader in `boot_a` (chain) | **done** | XNU boots; `=== handover: giving process 1 to launchd ===` |
| XNU | **boots, keeps time** | `Darwin Kernel Version 22.5.0`; CNTFRQ 13 MHz, deadlines exact to 80 ticks |
| iOS user space | **launchd is PID 1** | `system/com.apple.logd`, `backboardd`, `notifyd`, `logd_helper[31]` |
| SpringBoard | **loads, does not reach the lock screen** | `SpringBoard[17]`, 841 images, 120,528 method lists checked, 0 bad; thread count 2 → 3 → 4 across boots |

Detailed record, including every withdrawn claim: [`docs/EXPERIENCE.md`](docs/EXPERIENCE.md).

## Trackers

Device page: [redmi-note-13-pro-plus-5g](https://hackios.appaiproxy.com) on the iOSOnAnd tracker, `boot: in-progress`.
See `AGENTS.md`.
