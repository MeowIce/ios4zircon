# The zircon device package

Everything this port knows about the Redmi Note 13 Pro+ 5G (MT6886), by layer.

| Path | What it is |
|---|---|
| `mtkloader/` | the bare-metal loader packed in front of Android's kernel (from hakios-device-duchamp, MIT), with `platform.h` for this phone |
| `tools/chainboot.py` | header-v4 packer for this phone's 64 MiB `boot_a` (adapted from the same repo) |
| `tools/unpackboot.py` | unpack a v3/v4 boot image, for comparison and for repacking from a stock image |
| `tools/test_chainboot.py` | host test: synthetic image, unpack, repack, header and AVB footer preserved |
| `tools/mkfont8x16.py` | makes the loader's 8x16 text font (the bitmap is not committed) |
| `patches/0001-distnoted-system-session.patch` | places distributed notifications and the existing CommCenter substitute in the system session and checks the ramdisk before packing |

Measured values live in `mtkloader/platform.h`, each tagged `[dtb]`, `[cfg]`, `[phone]` or `[agent]`, with the node
or file it came from.

Before running `userland/build.sh` on the HakiOS base for Zircon, apply
`git apply /path/to/ios4zircon/device/zircon/patches/0001-distnoted-system-session.patch`
from the HakiOS checkout. Keep `com.apple.distnoted.xpc.daemon` in the explicit job list.
Rebuild `userland/root.apfs` and pass it as `ramdisk=` to the patched `xnuloader/mkpayload.py`.
`ramdisk1=` is `flashboot.apfs`, not the image containing the jobs. Packing both images checks the
`redwood` APFS volume for the two system services. A stale ramdisk must be rebuilt, not reused from
a previous kernel-only test.

## SpringBoard on iOS 16.7.16 (20H392)

Apply `device/zircon/patches/0004-springboard-20H392.patch` with `git apply` in the HakiOS checkout
before building `userland` for the arm64 `20H392` cache. Rebuild `libredwood-sb.dylib` and the
`redwood` ramdisk, not just the kernel. The patch changes the expected method addresses for this
cache only. Do not apply it to `20F66`. A `found … expected …; left alone` message means the
injector declined to replace an unrecognized implementation.

## Window server on iOS 16.7.16 (20H392)

Apply `device/zircon/patches/0006-window-server-20H392.patch` with `git apply` in the HakiOS
checkout before building `userland`. Rebuild `libredwood.dylib` and the `redwood` ramdisk.
This is the backboardd library, not `libredwood-sb.dylib`. Use only with the arm64 20H392 cache.
Look for `redwood: window server hooks installed` and actual update calls on USB. HID service
creation alone does not verify the display hooks.

## UIKit job sessions on 20H392

Apply `patches/0007-uikit-session.patch` after `0006` and rebuild `libredwood.dylib`. In the
`INJECT` list, use `/redwood/lib/libredwood.dylib backboardd runningboardd` for this library.
Keep the SpringBoard library entry and keep the `com.apple.runningboardd` daemon in `System`.
The bridge sets a missing session only for mobile UIKit application jobs. Check USB for
`RunningBoard app session default installed` and `UIKit job` before interpreting launch results.
A submitted job is not proof that the app reached its UI.

## Settings and debug boots on 20H392

Apply `device/zircon/patches/0008-debug-20H392.patch` in the HakiOS checkout before rebuilding
`userland/root.apfs`. It includes the on-demand `medialibraryd` job used by General → About and
aligns both build fields in the disposable `/private/var` migration seed with `20H392`.
Use this seed only for the fresh debug volume, never to skip migration of persistent data.
Keep `DROP_JOBS` clear of `com.apple.medialibraryd`. Repack the payload with the rebuilt ramdisk.

## Boot profiles

Apply `patches/0009-boot-profile.patch` after `0008` in the HakiOS checkout. Set
`ZIRCON_PROFILE=fast` on the existing `userland/build.sh` command and repack `root.apfs`.
Fast boots omit `com.redwood.demo` (including `rc.jobs` benchmarks and scheduled stack samples)
while removing `DYLD_PRINT_LIBRARIES` and `DYLD_PRINT_ENV` from generated jobs. Do not use fast
mode when testing a custom `RC_JOBS` script. USB console, crash diagnostics and CPU selection
are unchanged. Use `ZIRCON_PROFILE=debug` or omit the variable to keep the original jobs and tracing.

## GT9916R under XNU

Apply `patches/0005-gt9916r-xnu.patch` from this device package in the HakiOS checkout before
preparing XNU. For an already prepared XNU tree, apply the same patch with `git apply -p3` at
its root instead. Rebuild the kernel and check the unstripped binary for `_zircon_touch_thread`.
Build the loader with `-DZIRCON_TOUCH_DIAG=2 -DZIRCON_XNU_TOUCH=1`, without the 40-second
`ZIRCON_TOUCH_CAPTURE` mode. Only a verified controller gets `zircon_touch=1` and stays powered.
Do not use `touchscreen=1`: that selects Qualcomm hardware.

Keep these two entries in the `INJECT` list for `userland/build.sh` and check `/etc/inject.conf`
inside the packed `redwood` APFS volume:

```text
/redwood/lib/libredwood-sb.dylib SpringBoard
/redwood/lib/libredwood.dylib backboardd
```

`goodix: post` logs normalized samples entering `/dev/redwood-touch`. `redwood: input: sample`
comes from the backboardd reader. Neither alone proves the Home Screen responded. Test with one
or two fingers: holding five for 1.5 seconds requests a return to the loader.

## CPU allocation

The loader derives `cpus=` from `XNU_CORES` unless the build supplies its own `XNU_EXTRA_ARGS`.
For the loader-served UFS root, use `-DXNU_ROOT_UFS=1 -DXNU_CORES=6` with the watcher enabled.
CPU 0 serves storage and CPU 5 runs the watcher. Check `hw.activecpu` after delayed CPU startup,
not just the loader's list of cores.

## MT6363 power key

For a fresh HakiOS `mtk` checkout at `a962798`, apply the key driver **before** generating the XNU tree.
Run from the Zircon repository root with `HAKIOS_ROOT` pointing to that checkout:

```bash
git -C "${HAKIOS_ROOT:?}" apply "$PWD/device/zircon/patches/0003-mt6363-power-key.patch"
sh "$HAKIOS_ROOT/tools/test-mt6363-keys.sh"
```

Use `buttons=3`. On Zircon, a short press changes `TOPSTATUS` from `0x1e` to `0x1c` and release
restores `0x1e`. [Three presses confirmed kernel detection](../../docs/EXPERIENCE.md#1416-mt6363-power-key-transitions-confirmed-2026-12-15),
not iOS lock or wake. A timeout logs the expected PMIF state and the last `SW2_STA` sample.

## Panthor capability probe and native Metal test

Apply the kernel overlay after generating the Zircon XNU tree. Apply the
userland probe separately to the HakiOS checkout:

```bash
patches="$PWD/device/zircon/patches"
git -C "${XNU_SRC:?}" apply "$patches/0006-xnu-panthor-probe.patch"
git -C "${HAKIOS_ROOT:?}" apply "$patches/0007-panthor-userland-probe.patch"
patch -d "${MESA_SRC:?}" -p1 < "$HAKIOS_ROOT/tools/mesa/panthor-flush.patch"
```

The probe checks the GPU and CSIF query layouts, the read-only flush ID
mapping, and bounded command-stream readback. It does not verify rendering.

For the experimental 20H392 compositor, apply the Panthor userland patch before
`0006-window-server-20H392.patch` and `0007-uikit-session.patch`. Keep the SpringBoard
patch and both injection entries described above. Build the patched Panfrost Mesa library
and set `GL=1 METAL=1` for the ramdisk. Set `QC_METALLIB` to the local 20H392
`System/Library/Frameworks/QuartzCore.framework/default.metallib` and set
`ZIRCON_WALLPAPER` to the absolute path of `device/zircon/waves.png` or another local still.
SpringBoard loads it by content from `/redwood/share/wallpaper.jpg`. `sb_wallpaper=0`
disables the still. This does not enable animated posters.

Use the matching loader and XNU overlay together. The loader needs `ZIRCON_GPU_SNAPSHOT=1`,
`ZIRCON_GPU_MAILBOX=4`, a local `gpufw` payload entry and `camtl=1` in `XNU_EXTRA_ARGS`.
It reserves 4 MiB and passes `mtkgpu_mb=4`. The compositor path admits the launchd-started
`backboardd` executable, not all mobile processes. Confirm `Panthor screen Mali-G610
(Panfrost) via RedwoodPanthor`, GPU retirements and framebuffer swaps together. The panel
copy still uses the CPU. See [hardware results](../../docs/EXPERIENCE.md#1438-native-metal-compositor-on-20h392).

## USB-C logging in XNU

A loader with USB support can only stream until handoff unless the **same XNU tree used for the
payload** also includes the console. For each fresh Zircon kernel tree, run from this repository's
root with `XNU_SRC` set to its absolute path (including the `-mt6363` suffix when building that variant):

```bash
set -e
device="$PWD/device/zircon"
git -C "${XNU_SRC:?}" apply "$device/patches/0002-xnu-usb-console.patch"
install -m 644 "$device/xnu/mtk_usb_console.c" "$XNU_SRC/pexpert/arm/"
install -d "$XNU_SRC/pexpert/usb_console"
install -m 644 "$device"/usb_console/{control.h,protocol.h,mtu3_ep0.h,mtu3_ep0.c} "$XNU_SRC/pexpert/usb_console/"
```

Export `XNU_SRC` before running HakiOS `xnu-build.sh`. Before packing, check the matching
`mach.development.bcm2837.unstripped` with `llvm-nm` for `_mtk_usb_console_irq`,
`_mtk_usb_console_log_putc` and `_mtu3_ep0_service`. A working loader alone is not proof of XNU capture.
