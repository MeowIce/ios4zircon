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

## Replies

- **Always answer in English**, whatever language the prompt is written in.

## Commit messages (owner's style, learned from their own repositories)

**Subject line: `type(scope): lowercase imperative summary`.** Conventional Commits, but the summary is a
**sentence fragment with no capital letter and no full stop**, and it says what changed and why in the same breath.

- Types in use: `fix`, `feat`, `docs`, `test`, `chore`, `revert`, `refactor`.
- Scope is the module, subsystem or file group, and **two are allowed when the change spans them**:
  `fix(embedfix, aichat): ...`. A change with no single scope drops the parentheses: `fix: round-five audit fixes`.
- One scope is **camelCase as the code spells it** (`fix(urlGuard)`, `fix(embedfix)`), not invented words.
- The subject may carry **two clauses joined by a semicolon** when the change has two halves:
  `fix(embedfix, aichat): cap the payload and anchor the expander; release quota on cooldown`.
- **No emoji, no trailing issue number, no "update" or "improve" as the whole verb.**

**Body: prose paragraphs, separated by a blank line, wrapped at about 100 columns.** It says **what was wrong, what
the measurement was, and what the change does** — in that order, in complete sentences, with the real numbers,
identifiers and paths quoted exactly.

- **Lead with the defect, not the fix.** *"`127.0.0.1.nip.io`, `lvh.me` and `localtest.me` all passed the guard"* —
  then what happens now.
- **Quote the measurement.** *"three cards plus a quote and a translation reached 21 771 characters against a 4000
  limit"*, *"A shared character budget now flows from the reply builder into the container"*.
- **Name the code spellings**, in backticks: `tcoProvider`, `restoreActiveGames`, `10003`.
- **No bullet lists, no headings, no "Fixes #N".** Plain paragraphs only.
- **No emoji, no excited adjectives, no summary line.** The last paragraph states what is now true.
- A commit that is only a record (`docs(...)`) may be one short body sentence or no body at all.
- **Never mention the agent, the session, or that a tool wrote it.**

## Device safety

- Never write any `*_b` partition. `boot_a` only, and only after `docs/rescue.md` is re-checked.
- Every `adb`/`fastboot` call names the serial, directly or through `zircontool`.
- Ask the owner before: flashing, erasing, `--set-active`, or anything that touches `userdata`/`xnusys`.
- No Apple files, no vendor firmware, no device dumps, no personal data in the repository or in tracker text.

## Researching (owner, 2026-12-11; renamed and tightened 2026-12-12)

**Guessing is forbidden.** Do not state a cause, a defect or a conclusion that has not been read out of
the hardware, the binary or the source. A theory is not a finding: label it as a theory, or do not write
it down.

- **Probe the actual hardware first.** `adb` into Android and read the live tree, the real registers and
  the real `/proc/cmdline`: `/proc/device-tree`, `/sys/class/drm`, `/sys/class/graphics`, `dmesg`,
  `sys.boot_completed`. These are ground truth for panel mode, ramoops layout, node names and firmware
  behaviour. This repository has already paid for skipping this step: a "misc request boot loop" claim
  was refuted by runs 112/114 in one `grep`.
- **Probe the actual libraries.** Read the Mach-O headers of the binary in question before theorising
  about it: `llvm-objdump --macho --private-headers`, `--dylibs-used`, `--bind`, `nm`, and the dyld
  shared cache itself. `strings` alone is not evidence about linkage; it finds names in data that is
  never loaded.
- **ALWAYS REMEMBER: do not hesitate to use the web search.** It gives key and valuable information —
  updates, issues, pull requests, documentation, wikis, blog posts, port notes, lab notebooks — and it is
  free and unlimited here. **Search as much as you want, as many times as you need.** Never weigh a search
  against the cost of a flash: one search costs seconds, one boot costs minutes and can be wrong.
- **Use the web search for every ambiguous bug, and use it early.** It is the cheapest way to find the
  answer: this repository paid for skipping it. Nine hours were spent measuring a lock in `SpringBoard`
  (runs 162-174, §15.417-15.423) before one search of the base project's `Documentation/darwin26-boot.md`
  named the mechanism, the fix and the reason to doubt it. It carries material that is in no local file,
  and it shows how others brought up their own devices. Search the exact error string, the syscall, the
  Mach service name or the symptom before reasoning about it, and search again for each new symptom a run
  produces. **A struct layout, a file format, a constant — search for the definition before reading it out
  of bytes by hand**: `docs/EXPERIENCE.md` §15.485-15.497 spent four boots and three wrong readings on a
  method-list header that one search of `objc4`'s `method_list_t` would have settled in a minute.
- **Consult the official HakiOS material:** `https://hakios-developers.com/#/port/`, its port entries,
  `https://github.com/oosexgang/hakios-xnu-kernel` (`Documentation/`, `kernel/patches/`, per-device
  packages), and the device repositories on the registry.
- **Read GitHub source, issues and pull requests, not just READMEs.** A port's `docs/` and its commit
  history carry the measurements; an issue or PR often names the failure and the fix outright.
  `dipa-studio/ios-sweet` (`NOTES.md`) is the closest prior art for this iOS build and is worth reading
  end to end before any new theory about the userland.
- **Record what was read in `docs/EXPERIENCE.md` section 14**, and state which claim each fact refutes,
  so the next agent does not repeat the search.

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
