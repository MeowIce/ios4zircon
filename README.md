<img width="1920" height="1173" alt="ios4zircon" src="https://github.com/user-attachments/assets/0b7f2484-7e79-4269-a7db-246ffeaca681" />

XNU (Darwin, iOS 16.7.16 user space) on the Mediatek **MT6886** (Dimensity 7200-Ultra), Mali-G610 MC4, with Android kept
on slot B.

- Design: [`docs/superpowers/specs/2026-12-11-ios-on-zircon-design.md`](docs/superpowers/specs/2026-12-11-ios-on-zircon-design.md)
- Plan: [`docs/superpowers/plans/2026-12-11-ios-on-zircon.md`](docs/superpowers/plans/2026-12-11-ios-on-zircon.md)
- Reference set: [`REFS.md`](REFS.md)
- Debug entry point: `tools/zircontool` (`cargo run -- boot-log`; live capture: `cargo run -- usb-log --output xnu-usb.log`).
- After an XNU test starts, run `zircontool return-fastboot --serial <serial> <timeout-seconds>` alongside USB capture. It waits for Android, reboots to Fastboot, and confirms Fastboot responds. Use a one-shot XNU boot with `XNU_RETURN_AFTER` set long enough to capture the verdict and `XNU_WATCH_SECONDS` set later to reset a hang. Allow time for Android to boot in the host timeout. This command does not flash or switch slots.

Slot A is the experiment; slot B stays HyperOS. No Apple or vendor files are kept here: no IPSW, no firmware, no device
dumps.

## Status

**Bring-up goal reached:** native XNU boots iOS 16.7.16 (20H392) to an interactive Home Screen on
Redmi Note 13 Pro+ 5G. Settings opens and scrolls, and General → About displays device information.
The Lock Screen and swipe to unlock have not been independently verified.

Debug boots have taken over 15 minutes. Some icons are missing, some Settings pages crash, and
Control Center can freeze when toggling Airplane Mode, Personal Hotspot or AirDrop.

| Area | State | Evidence |
|---|---|---|
| Device read (model, codename, SoC, slot, lock state) | done | `docs/bringup/device.md` |
| Debug tool (`zircontool boot-log`) | done (host) | `cargo test` in `tools/zircontool` |
| USB-C live log | verified through SpringBoard startup | `zircontool usb-log --output xnu-usb.log`; bursts can drop bytes. Panic capture remains unverified. See [XNU build steps](device/zircon/README.md#usb-c-logging-in-xnu). |
| Loader in `boot_a` (chain) | **done** | XNU boots; `=== handover: giving process 1 to launchd ===` |
| XNU | **boots, keeps time** | `Darwin Kernel Version 22.5.0`; CNTFRQ 13 MHz, deadlines exact to 80 ticks |
| iOS user space | **launchd is PID 1** | `system/com.apple.logd`, `backboardd`, `notifyd`, `logd_helper[31]` |
| SpringBoard | **Interactive Home Screen** | Six active CPUs; touch confirmed in iOS. |
| Input | Working | Goodix GT9916R over SPI3; MT6363 power key press and release verified in XNU. |
| Applications | Partial | Settings launches and scrolls. About shows iPhone X, LL/A, the iPhone name and iOS version. |
| GPU acceleration | Native Metal test verified; UI still CPU rendered | The Mali-G610 MC4 rendered a 64-shader mosaic through Redwood Metal and Panthor. A CPU copy presented it on the panel. |

Detailed record, including every withdrawn claim: [`docs/EXPERIENCE.md`](docs/EXPERIENCE.md).

## Trackers

Device page: [Redmi Note 13 Pro+ 5G](https://hackios.appaiproxy.com/device/redmi-note-13-pro-plus-5g) on the iOSOnAnd tracker, `boot: works`.
See `AGENTS.md`.

