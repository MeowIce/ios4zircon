# USB-C Boot Log Console Implementation Plan

> **For agentic workers:** Implement natively in this session; use TDD for protocol and device behavior.

**Goal:** Stream loader and XNU logs to Windows over USB-C without Android.

**Architecture:** WinUSB control transfers over MTU3 EP0. Loader polls EP0; XNU handles its GIC interrupt. Both stages expose a bounded sequence-numbered log ring. Host polls chunks, reports gaps, and reconnects after resets.

**Tech Stack:** Rust `nusb` host CLI; freestanding C loader; XNU C/ARM64; existing MTK MTU3 and XNU GIC interfaces.

**Spec:** `docs/superpowers/specs/2026-12-14-usb-c-console-design.md`

## Global Constraints

- Use read-only USB requests; no flash or storage commands.
- Keep log output nonblocking and bounded.
- Do not touch `userdata`, `xnusys`, or any `*_b` partition.
- Check controller state before register writes; do not guess PMIC or secure-monitor sequences.

## Review Focus

- Ring wrap or a stale host cursor: host reports exact loss and resumes at oldest available byte.
- Stage changes or device reset: host resets cursor without duplicating or skipping unread data.
- Windows enumeration: device exposes valid WinUSB OS 2.0 descriptors and EP0 handles standard requests.
- USB controller not ready: driver exits without mutating power/PHY state.
- No host attached: logging continues without blocking or overflowing outside the bounded ring.

---

### Task 1: WinUSB host capture

**Files:**
- Modify: `tools/zircontool/src/usb_console.rs`
- Existing: `tools/zircontool/Cargo.toml` already depends on `nusb`; `src/main.rs` already exposes `usb-log`.

**Interfaces:**
- Produces: existing `capture(output_path: &Path) -> io::Result<()>` opens WinUSB interface 0, sends vendor `GET_LOG` control requests, and writes log bytes to stdout and the output file.
- Wire response: 8-byte header, protocol version 1, stage, flags, little-endian sequence and payload length; maximum payload 56 bytes.

- [ ] Add tests for malformed packet, stage restart, sequence gap, and sequence wrap.
- [ ] Run `cargo test --manifest-path tools/zircontool/Cargo.toml --lib usb_console` and confirm expected failures first.
- [ ] Implement bounded packet parsing, cursor updates, reconnect handling, and the existing `usb-log --output <file>` capture path using `nusb`.
- [ ] Run the focused Rust tests and `cargo check --manifest-path tools/zircontool/Cargo.toml`.

### Task 2: Shared EP0 wire protocol

**Files:**
- Create: `device/zircon/usb_console/protocol.h`
- Create: `device/zircon/usb_console/protocol_test.c`

**Interfaces:**
- `usb_log_packet_build(...)` encodes the same v1 header as the Rust parser.
- `usb_log_ring_append(...)` and `usb_log_ring_read(...)` maintain a bounded, sequence-numbered ring.

- [ ] Add host-compiled C tests for packet bytes, truncation, ring wrap, and stale cursors.
- [ ] Run the C test and confirm expected failures first.
- [ ] Implement only the ring and packet helpers required by EP0.
- [ ] Run the protocol C test with the repository's available Clang.

### Task 3: MTU3 EP0 in loader and XNU

**Files:**
- Create: `device/zircon/mtkloader/usb_console.c`
- Modify: `device/zircon/mtkloader/mtkdbg.h`
- Modify: `device/zircon/mtkloader/build.sh`
- Create: `device/zircon/xnu/mtk_usb_console.c`
- Modify: `refs/hakios-xnu-kernel/xnu/files/pexpert/arm/` and XNU overlay integration

**Interfaces:**
- Loader exports nonblocking `usb_console_log_putc()` and `usb_console_poll()`.
- XNU exports `mtk_usb_console_log_putc()` and an MTU3 IRQ handler registered after GIC setup.
- Both answer standard EP0 enumeration requests, Microsoft OS 2.0 descriptors, and vendor `GET_LOG` requests.

- [ ] Add a fake-register test for EP0 request dispatch, standard setup requests, and `GET_LOG` before writing the controller implementation.
- [ ] Run that test and confirm expected failures first.
- [ ] Implement only the required EP0 state machine and check MTU3 clock-ready status before initialization.
- [ ] Wire loader logging and build its freestanding image.
- [ ] Add the XNU source through the existing XNU overlay/export mechanism and build the kernel.
- [ ] Run focused host protocol tests and both component builds.

### Task 4: Device and Windows end-to-end verification

**Files:**
- Modify: `README.md` with the host command and verified device prerequisites.

- [ ] Re-read `docs/rescue.md` before any `boot_a` flash.
- [ ] Flash only `boot_a`; never write `boot_b`.
- [ ] Run `zircontool usb-log --output <file>` on Windows while the phone boots.
- [ ] Verify loader and XNU stage markers, ordered log output, loss reporting, and host reconnect after reset.
- [ ] Record only observed results; do not store device dumps or personal data in the repository.
