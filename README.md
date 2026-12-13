<img width="1920" height="1173" alt="ios4zircon" src="https://github.com/user-attachments/assets/0b7f2484-7e79-4269-a7db-246ffeaca681" />

XNU (Darwin, iOS 16.5 user space) on the Mediatek **MT6886** (Dimensity 7200-Ultra), Mali-G610 MC4, with Android kept
on slot B.

- Design: [`docs/superpowers/specs/2026-12-11-ios-on-zircon-design.md`](docs/superpowers/specs/2026-12-11-ios-on-zircon-design.md)
- Plan: [`docs/superpowers/plans/2026-12-11-ios-on-zircon.md`](docs/superpowers/plans/2026-12-11-ios-on-zircon.md)
- Reference set: [`REFS.md`](REFS.md)
- Running record: [`docs/EXPERIENCE.md`](docs/EXPERIENCE.md), currently through §15.508
 
**XNU boots on the phone and starts the real iOS user space**: `launchd` takes process 1, the daemons spawn, and
`SpringBoard` starts and maps its 65 images from the dyld shared cache. It then stops inside `dyld`'s image
notification — the lock screen and home screen have not been reached. Slot A is the experiment; slot B stays
HyperOS and still boots. No Apple or vendor files are kept here: no IPSW, no firmware, no device dumps.

## Status

| Area | State | Evidence |
|---|---|---|
| Device read (model, codename, SoC, slot, lock state) | done | `docs/bringup/device.md` |
| Debug tool (`zircontool boot-log`) | done (host) | `cargo test` in `tools/zircontool` |
| Loader in `boot_a` (chain) | done | `device/zircon/mtkloader`, boots from `boot_a` |
| XNU 8796.121.2 (Darwin 22.5.0) | boots | APFS from UFS, `launchd` as pid 1, `docs/EXPERIENCE.md` §15.35x–§15.40x |
| iOS user space to `SpringBoard` | reaches it | `SpringBoard` pid 12, 65 cache images mapped, §15.445 |
| **Lock screen / home screen** | **not reached** | **`SpringBoard` stops in `dyld4::prepare` → `notifyObjCInit` → `libobjc`'s `prepareMethodLists`, §15.486** |
| Android on slot B | intact | boots on every experiment boot |

### Where it stops

`SpringBoard`'s only thread is inside `dyld4::prepare`'s `RuntimeState::notifyObjCInit`, in `libobjc`'s
`prepareMethodLists`. It is in `TH_WAIT|TH_UNINT` on a plain wait queue with a 541 µs deadline, 4,431 times, at 1.3 %
of a core — a timed wait, not a spin. Every frame is named from the shared cache's own symbol table; see
`docs/EXPERIENCE.md` §15.435–§15.508 for the chain and for the seventeen claims this record has withdrawn.


## Trackers

Device page: _pending registration_ (iOSOnAnd tracker). See `AGENTS.md`.
