# The zircon device package

Everything this port knows about the Redmi Note 13 Pro+ 5G (MT6886), by layer.

| Path | What it is |
|---|---|
| `mtkloader/` | the bare-metal loader packed in front of Android's kernel (from hakios-device-duchamp, MIT), with `platform.h` for this phone |
| `tools/chainboot.py` | header-v4 packer for this phone's 64 MiB `boot_a` (adapted from the same repo) |
| `tools/unpackboot.py` | unpack a v3/v4 boot image, for comparison and for repacking from a stock image |
| `tools/test_chainboot.py` | host test: synthetic image, unpack, repack, header and AVB footer preserved |
| `tools/mkfont8x16.py` | makes the loader's 8x16 text font (the bitmap is not committed) |
| `patches/0001-distnoted-system-session.patch` | makes `distnoted` available to system-domain iOS jobs |

Measured values live in `mtkloader/platform.h`, each tagged `[dtb]`, `[cfg]`, `[phone]` or `[agent]`, with the node
or file it came from.

Before running `userland/build.sh` on the HakiOS base for Zircon, apply
`git apply /path/to/ios4zircon/device/zircon/patches/0001-distnoted-system-session.patch`
from the HakiOS checkout. Keep `com.apple.distnoted.xpc.daemon` in the explicit job list.
