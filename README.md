<img width="1920" height="1173" alt="ios4zircon" src="https://github.com/user-attachments/assets/0b7f2484-7e79-4269-a7db-246ffeaca681" />

XNU (Darwin, iOS 16.7.16 user space) on the Mediatek **MT6886** (Dimensity 7200-Ultra), Mali-G610 MC4, with Android kept
on slot B.

- Design: [`docs/superpowers/specs/2026-12-11-ios-on-zircon-design.md`](docs/superpowers/specs/2026-12-11-ios-on-zircon-design.md)
- Plan: [`docs/superpowers/plans/2026-12-11-ios-on-zircon.md`](docs/superpowers/plans/2026-12-11-ios-on-zircon.md)
- Reference set: [`REFS.md`](REFS.md)
- Debug entry point: `tools/zircontool` (`cargo run -- boot-log`; live capture: `cargo run -- usb-log --output xnu-usb.log`).

Slot A is the experiment; slot B stays HyperOS. No Apple or vendor files are kept here: no IPSW, no firmware, no device
dumps.

## Status

XNU boots on the phone and hands PID 1 to `launchd`. On iOS 16.7.16 (20H392), the Apple logo and progress bar
reached about 90% during an 18-minute test. **The Lock Screen and Home Screen remain unverified.**

| Area | State | Evidence |
|---|---|---|
| Device read (model, codename, SoC, slot, lock state) | done | `docs/bringup/device.md` |
| Debug tool (`zircontool boot-log`) | done (host) | `cargo test` in `tools/zircontool` |
| USB-C live log | verified through SpringBoard startup | `zircontool usb-log --output xnu-usb.log`; bursts can drop bytes. Panic capture remains unverified. See [XNU build steps](device/zircon/README.md#usb-c-logging-in-xnu). |
| Loader in `boot_a` (chain) | **done** | XNU boots; `=== handover: giving process 1 to launchd ===` |
| XNU | **boots, keeps time** | `Darwin Kernel Version 22.5.0`; CNTFRQ 13 MHz, deadlines exact to 80 ticks |
| iOS user space | **launchd is PID 1** | `system/com.apple.logd`, `backboardd`, `notifyd`, `logd_helper[31]` |
| SpringBoard | **runs; UI not verified** | `dyld[17]` loads `libobjc-trampolines.dylib`; `ustacks: SpringBoard[17]` at 44.978 s |

Detailed record, including every withdrawn claim: [`docs/EXPERIENCE.md`](docs/EXPERIENCE.md).

## Trackers

Device page: [Redmi Note 13 Pro+ 5G](https://hackios.appaiproxy.com/device/redmi-note-13-pro-plus-5g) on the iOSOnAnd tracker, `boot: in-progress`.
See `AGENTS.md`.

