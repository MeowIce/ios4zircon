# Agents working in this repository

## Language and crate rules

1. **Import before writing.** Popular crates.io libraries first for standard formats and protocols (`uefi`,
   `android-sparse`, `lzfse_rust`, `lzma-rs`, `flate2`, `zip`, `plist`, `object`, `goblin`, `gimli`, `addr2line`,
   `ureq`, `clap`, ...). Then akshaynexus/OneiOS's crates as Cargo git dependencies (`oneios-image`, `oneios-phone`,
   `oneios-ksym`, `oneios-log`, `oneios-ioslog`, ...; MIT). Only when neither covers it: new Rust.
2. **Call existing CLIs, do not reimplement them.** `op10tool` (iOSPlus10) and `oneios-tool` (OneiOS) are installed
   with `cargo install --git`; `zircontool` wraps them.
3. **C or C++ only where Rust cannot go:** XNU itself, IOKit C++ interfaces, patches to existing C, vendor ABIs.
4. **No Python in anything that ships or runs on the device.** Python is fine for small development scripts.
5. Credit and license every imported or reused crate or file. GPL sources (MediaTek vendor drivers, Mesa, Open
   Mapple's GPU driver) are read for register values and sequences, never copied into APSL/MIT code.
6. `zircontool` subcommands: `boot-log`, `panic`, `log --follow`, `ctl`, `phone`, `image`, `doctor`. New host tooling goes
   in as a subcommand, in the same style.

## Device safety

- Never write any `*_b` partition. `boot_a` only, and only after `docs/rescue.md` is re-checked.
- Every `adb`/`fastboot` call names the serial, directly or through `zircontool`.
- Ask the owner before: flashing, erasing, `--set-active`, or anything that touches `userdata`/`xnusys`.
- No Apple files, no vendor firmware, no device dumps, no personal data in the repository or in tracker text.

## Research before guessing (owner, 2026-12-11)

- **Use the web search whenever a bug is ambiguous.** It is free and unlimited here; do not sit on a
  hypothesis and burn boot cycles when other people have already hit the same failure.
- **Consult the official HakiOS material first:** `https://hakios-developers.com/#/port/` and its
  port entries, `https://github.com/oosexgang/hakios-xnu-kernel` (docs under `Documentation/`,
  `kernel/patches/`, the per-device packages), and the device repositories listed on the registry.
- **Read GitHub source, issues and pull requests, not just READMEs.** A port's `docs/` and its commit
  history carry the measurements; an issue or PR often names the failure and the fix outright.
- Search the exact error string before theorising about it. `Library not loaded: libSystem` and
  `vm_shared_region_start_address() failed` each have an answer already written down elsewhere.
- Record what was read in `docs/EXPERIENCE.md` section 14, so the next agent does not repeat the
  search.

## Build facts

- Kernel: `xnu-deps/setup.sh` + theos (Linux cctools, iPhoneOS16.5 SDK); `xnu-build.sh`; no Mac required.
- Loader: `clang --target=aarch64-linux-gnu -ffreestanding -mgeneral-regs-only -mstrict-align`, linked with `ld.lld`.
- Boot image: header v4, page 4096, `signature` page preserved (duchamp `tools/chainboot.py` semantics).

## iOSOnAnd tracker

This port: repo `MeowIce/hakios-device-zircon`, phone slug **pending registration** (`repo-add --new-device`).
Follow the `iosonand-tracker` skill (`.claude/skills/iosonand-tracker/SKILL.md`; latest at
https://hackios.appaiproxy.com/SKILL.md):

- keep `cli.mjs` outside the repo (`~/.local/share/iosonand/cli.mjs`) and check its sha256 before running;
- ask once how tracker updates and release posts should go (`auto`, `ask`, `off` in
  `~/.config/iosonand/agent-prefs.json`), then update after a boot or release as chosen;
- always ask and show the file and caption before uploading any image or video;
- only claim what a log, capture or pushed doc shows; unproven stays `unknown`.

## Provenance rule (owner, 2026-12-11)

<local checkout of the previous project, path kept in .work/LOCAL-NOTES.md> is a **reference only**: read it for measured facts
(addresses, registers, behaviour observed on this phone), never copy code, build outputs or binaries from it into this
port. In particular its `out/zircon/xnu/macos/kernel` and `payload.bin` are not used here; the XNU payload is built from
this port's own base (`oosexgang/hakios-xnu-kernel`, branch `mtk`) and its own device package.
