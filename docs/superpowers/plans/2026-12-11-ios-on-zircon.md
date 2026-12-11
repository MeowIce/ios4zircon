# iOS on zircon (Redmi Note 13 Pro+) — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Boot Apple's XNU on the Redmi Note 13 Pro+ (`zircon`, MT6886) from slot A without touching slot B, and keep the
phone's own log road (LK framebuffer + pstore) so every failure is readable.

**Architecture:** HackiOS MediaTek lineage. `mtkloader` (bare metal, MMU off) is packed in front of Android's own kernel
inside a header-v4 `boot_a` image; on a marker it starts an XNU payload instead, and Android comes back afterwards with
the log in ramoops. Device knowledge lives in `device/zircon/` (board file + SoC file + `platform.h`), not in drivers.

**Tech Stack:** C (loader, kernel drivers), Rust (host tooling), Python (image packing, upstream tools), plain POSIX
scripts. No Python ships on the device.

**Spec:** `docs/superpowers/specs/2026-12-11-ios-on-zircon-design.md`

## Global Constraints

- Never write `boot_b`, `init_boot_b`, `vendor_boot_b`, `lk_b`, `dtbo_b`, `vbmeta_b`, or any `*_b` partition.
- Every fastboot/adb command names the serial the phone (serial read at run time) or is issued through `zircontool`, which does.
- No Apple files, no vendor firmware, no device dumps, no screenshots in the repository.
- Every claim about hardware behaviour is backed by a log line, a photo, or a pushed doc; otherwise it stays `unknown`.
- Loader is built `-mgeneral-regs-only -mstrict-align -fno-builtin` (MMU off: device memory).
- Boot-image packing must keep the stock `signature` page and AVB footer positions (duchamp `tools/chainboot.py` shape).
- Tooling: import crates (crates.io, then `oneios-*` git crates) before writing new code; C only where Rust cannot go.

## Review Focus

- A loader image that hangs in `boot_a` before LK reads keys: the recovery path is the LK fastboot key combo only
  (`fastboot reboot fastboot`/fastbootd is inside `boot` and therefore unavailable). Task 3 pins it.
- `platform.h` values copied from another SoC: a wrong SPMI or framebuffer base hangs the bus silently. Task 5 pins each
  value to a DT node or to a probe log.
- Header-v4 repack: a wrong `signature_size`/AVB footer makes LK reject the image (no boot, no log). Task 4 pins round-trip.
- pstore is root-only: any task that claims to read a log must show the root path it used. Tasks 5–7 pin it.
- GPU power sequencing on a CSF part: a rail left off makes MMIO reads hang. Task 10 pins read-only probing first.

---

### Task 1: Repository scaffold, refs, and one debug CLI

**Files:**
- Create: `REFS.md`, `.gitignore`, `AGENTS.md`, `README.md`
- Create: `device/zircon/device.conf`, `device/zircon/platform.h`
- Create: `tools/zircontool/Cargo.toml`, `tools/zircontool/src/main.rs`, `tools/zircontool/src/ramoops.rs`
- Test: `tools/zircontool/tests/ramoops_decode.rs`

**Interfaces:**
- Produces: `zircontool boot-log [--serial S]`, `panic`, `log --follow`, `ctl`, `phone`, `image`, `doctor`.
- Produces: `ramoops::decode(&[u8]) -> Vec<Record>` with `Record { kind: RecordKind, at: u32, text: String }`,
  `RecordKind::{Console, Pmsg, Dmesg, Unknown}`.

- [ ] **Step 1: Write the failing test** for the ramoops decoder — a synthetic zone with signature `DBGC`, `start`, `size`
      and a wrapping text payload must decode to records in write order, and a zone with a bad signature must return
      `Err(DecodeError::NoSignature)`.

```rust
#[test]
fn decodes_wrapped_console_in_write_order() {
    let buf = synth_zone(b"one\0two\0", 8);          // helper writes DBGC header, start=wrapped offset
    let recs = ramoops::decode(&buf).unwrap();
    assert_eq!(recs[0].text, "two\0");
    assert_eq!(recs[1].text, "one\0");
}
```

- [ ] **Step 2: Run it, see it fail** — `cargo test --manifest-path tools/zircontool/Cargo.toml` → FAIL (`decode` missing).

- [ ] **Step 3: Implement** `ramoops::decode` (header: `DBGC`, `start`, `size`, then text; records are NUL-separated),
      and `main.rs` with clap subcommands that (a) call `adb -s <serial> shell su -c 'dd if=/dev/block/by-name/pstore'`
      for `boot-log`/`panic`, (b) exec `op10tool`/`oneios-tool` when present for `ctl`, `image`, `phone`, (c) print an
      actionable message when a wrapped binary is absent. `--serial` defaults to `zircon` if exactly one device.

- [ ] **Step 4: Run test + CLI smoke** — `cargo test` PASS; `cargo run -- --help` lists all subcommands;
      `cargo run -- boot-log --dry-run` prints the exact adb command it would run (no device access in tests).

- [ ] **Step 5: Commit** `feat(tool): zircontool with ramoops decoder`.

---

### Task 2: Pin the reference set

**Files:** `REFS.md` (already drafted; verify each line against `git ls-remote`), `refs/` stays ignored.

- [ ] **Step 1:** For each row, run `git ls-remote <repo> refs/heads/<branch>` and confirm the commit in the file.
- [ ] **Step 2:** Add a `# verified <date>` marker per row; fail loudly (exit 1) on mismatch in `script/check-refs.sh`.
- [ ] **Step 3:** `script/check-refs.sh` runs in `make check`; commit.

---

### Task 3: Rescue path, proven before anything is written

**Files:** `docs/rescue.md`

- [ ] **Step 1:** With slot B booting Android, run `adb reboot bootloader`; confirm `fastboot devices` shows
      the phone (serial read at run time) (measured 2026-12-11: OK).
- [ ] **Step 2:** Confirm `fastboot getvar unlocked` prints `yes`, `fastboot getvar current-slot` prints `b`, and
      `fastboot getvar product` prints `zircon`. Record the three outputs verbatim in `docs/rescue.md`.
- [ ] **Step 3:** Confirm the phone returns to Android with `fastboot reboot` and `sys.boot_completed=1`.
- [ ] **Step 4:** Commit `docs: rescue path (LK fastboot only; fastbootd unavailable)`.

---

### Task 4: Chain-only image (loader in front of Android's own kernel, slot A)

**Files:** Create `device/zircon/mtkloader/` (board constants), `device/zircon/tools/chainboot.py` (adapted from
duchamp's header-v4 packer), `script/chain-only.sh`.

**Interfaces:** `chainboot.py <stock boot.img> <program.bin> <out.img>` keeps header page, ramdisk, signature page, AVB
footer; refuses images whose unpacked kernel would reach LK's DTB.

- [ ] **Step 1: Round-trip test** (no phone): unpack a synthetic v4 image, repack unchanged, byte-compare outside the
      kernel region; assert `kernel_size`, `signature_size` and footer offsets are preserved.
- [ ] **Step 2: Run it** — `python3 -m pytest device/zircon/tools/test_chainboot.py -q` → FAIL (tool missing), then PASS.
- [ ] **Step 3:** Build the standalone diagnostic loader (`fbdiag` shape) with `PLAT_*` from `platform.h`; it must print
      `zircon diag v1`, probe DRAM size and LK's framebuffer, then warm-reset into Android.
- [ ] **Step 4:** With owner present, `fastboot flash boot_a chain-only.img` then `fastboot reboot`; expected: panel
      shows the diag text, Android boots, `adb shell getprop sys.boot_completed` = `1`.
- [ ] **Step 5:** Record the observed lines in `docs/bringup/chain-only.md`; commit.

---

### Task 5: Board and SoC files from the live tree

**Files:** `device/zircon/platform.h`, `device/zircon/soc.conf`, `device/zircon/configs/zircon.config`,
`tools/probe.sh`, `docs/bringup/platform-values.md`

- [ ] **Step 1:** `zircontool doctor` prints every `PLAT_*` value in `platform.h` next to what the live FDT says
      (`/sys/firmware/fdt` via root, or the OSS DT source at commit `b012af2`), flagging mismatches.
- [ ] **Step 2:** Resolve the four known differences: TOPRGU `0x1c007000` (not `0x1c00a000`), SPMI `0x1c804000`,
      keypad `0x1c00e000`, panel `n16u_42_02_0a_dsc_vdo`.
- [ ] **Step 3:** Run on the phone; every row must be `[dtb]`-matched or `[measured]`. Commit with the log.

---

### Task 6: Root, pstore readback, and one-boot marker

**Files:** `docs/root.md`, `script/root-slot-a.sh`

- [ ] **Step 1:** Owner installs Magisk and patches `boot_a` from the phone; the plan's default is **slot A only**
      (`fastboot --set-active=a` after the patched image is proven), with slot B as the fallback (`--set-active=b`).
- [ ] **Step 2:** Prove `su -c 'ls /sys/fs/pstore'` and `zircontool boot-log` decodes the loader's ramoops text.
- [ ] **Step 3:** Prove the marker path: write `DARWIN-REDWOOD:BOOT-XNU` to `/dev/pmsg0`, reboot, loader prints
      `marker taken`, Android returns. Commit with the log.

---

### Task 7: XNU payload on zircon (memory map, board, screen, storage)

**Files:** `device/zircon/`, `xnu/` overlay additions, `docs/bringup/xnu-first-boot.md`

- [ ] **Step 1:** Build XNU from `oosexgang/hakios-xnu-kernel@mtk` + a `zircon` overlay; `make check` green on host.
- [ ] **Step 2:** Boot with `cpus=1`, screen only, watchdog 120 s; success = XNU's own banner on the panel and
      `loader_return` writing the log.
- [ ] **Step 3:** Add storage (UFSHCI `0x112b0000`, root in `xnusys` carved from `userdata` — owner re-confirms).
- [ ] **Step 4:** Add touch (GT9916R on SPI3, reset GPIO1, IRQ GPIO96) using ruby's measured sequence.

---

### Task 8: Tracker registration and per-area evidence

- [ ] **Step 1:** `repo-add MeowIce/hakios-device-zircon --new-device "Redmi Note 13 Pro+ 5G" --model zircon
      --soc "MT6886 (Dimensity 7200-Ultra)"`; record the slug.
- [ ] **Step 2:** `repo-lineage ... --base oosexgang/hakios-xnu-kernel --relation fork-of` and `uses` edges for
      `TheFormidable/hakios-device-duchamp`, `lky005/ruby-ios-bringup`, `open-mapple/mapple_gpu_mali`.
- [ ] **Step 3:** `status-set` for `boot`, `touch`, `gpu`, `metal` only with the source that shows it.

---

### Task 9: GPU (CSF) and Metal — after the first boot

- [ ] Read-only GPUEB/MFG probe first (`mtkgpu.h` shape), then power sequence, firmware, MCU, one queue, Panthor user
      client, then the Metal plugin. Each stage's evidence goes to `gpu-issue-add`/`gpu-set`.

### Task 10: Radios and audio — after the first boot

- [ ] Wi-Fi/BT via CONNSYS (`wifi@18000000`, EMI `0x1400000`, firmware from the phone's own `connsys_*` partitions);
      audio via MT6368 + AW882xx on I2C6. Both follow `redwood_connsys.c` / `redwood_sound.c` shapes.
