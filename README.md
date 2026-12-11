# iOS on `zircon` — Redmi Note 13 Pro+ 5G

XNU (Darwin, iOS 16.5 user space) on the Mediatek **MT6886** (Dimensity 7200-Ultra), Mali-G610 MC4, with Android kept
on slot B.

- Design: [`docs/superpowers/specs/2026-12-11-ios-on-zircon-design.md`](docs/superpowers/specs/2026-12-11-ios-on-zircon-design.md)
- Plan: [`docs/superpowers/plans/2026-12-11-ios-on-zircon.md`](docs/superpowers/plans/2026-12-11-ios-on-zircon.md)
- Reference set: [`REFS.md`](REFS.md)
- Debug entry point: `tools/zircontool` (`cargo run -- boot-log`)

Nothing here has booted on the phone yet. Slot A is the experiment; slot B stays HyperOS. No Apple or vendor files are
kept here: no IPSW, no firmware, no device dumps.

## Status

| Area | State | Evidence |
|---|---|---|
| Device read (model, codename, SoC, slot, lock state) | done | `docs/bringup/device.md` |
| Debug tool (`zircontool boot-log`) | done (host) | `cargo test` in `tools/zircontool` |
| Loader in `boot_a` (chain) | in progress | — |
| XNU | not started | — |

## Trackers

Device page: _pending registration_ (iOSOnAnd tracker). See `AGENTS.md`.
