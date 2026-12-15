#!/bin/bash
set -euo pipefail

HERE="$(cd -- "$(dirname -- "$0")" && pwd)"
HAKIOS_ROOT="${HAKIOS_ROOT:-$(cd -- "$HERE/../../../refs/hakios-xnu-kernel" && pwd)}"
LOG="$(mktemp)"
trap 'rm -f "$LOG"' EXIT

build() {
	HAKIOS_ROOT="$HAKIOS_ROOT" bash "$HERE/build.sh" "$@"
}

for mode in TOUCH_PROBE XNU_TOUCH; do
	if build -D"$mode"=1 >"$LOG" 2>&1; then
		echo "Zircon must not drive Duchamp pins via $mode" >&2
		exit 1
	fi
	grep -q 'Duchamp touch drive modes are unsafe' "$LOG" || { cat "$LOG" >&2; exit 1; }
done
build -DXNU_ROOT_UFS=1 -DXNU_CORES=6 -DXNU_WATCH_SECONDS=1800 -DZIRCON_TOUCH_DIAG=1 >/dev/null
grep -aFq 'touch: MT6368 VIBR enable=' "$HERE/mtkloader.bin"
if grep -aFq 'touch: VIBR enable=1 selector=4 verified' "$HERE/mtkloader.bin"; then
	echo 'read-only touch diagnostic contains the powered probe' >&2
	exit 1
fi
build -DXNU_ROOT_UFS=1 -DXNU_CORES=6 -DXNU_WATCH_SECONDS=1800 -DZIRCON_TOUCH_DIAG=2 >/dev/null
grep -aFq 'touch: active config panel' "$HERE/mtkloader.bin"
if build -DZIRCON_TOUCH_DIAG=1 -DZIRCON_TOUCH_CAPTURE=1 >"$LOG" 2>&1; then
	echo 'read-only mode accepted touch capture' >&2
	exit 1
fi
grep -q 'requires the powered diagnostic' "$LOG"
build -DXNU_ROOT_UFS=1 -DXNU_CORES=6 -DXNU_WATCH_SECONDS=1800 -DZIRCON_TOUCH_DIAG=2 -DZIRCON_TOUCH_CAPTURE=1 >/dev/null
grep -aFq 'TOUCH TEST:' "$HERE/mtkloader.bin"
for opts in '-DZIRCON_TOUCH_DIAG=1' '-DZIRCON_TOUCH_DIAG=2 -DZIRCON_TOUCH_CAPTURE=1'; do
	if build -DZIRCON_XNU_TOUCH=1 $opts >"$LOG" 2>&1; then
		echo 'accepted conflicting touch ownership' >&2
		exit 1
	fi
	grep -q 'needs powered handoff' "$LOG"
done
build -DXNU_ROOT_UFS=1 -DXNU_CORES=6 -DXNU_WATCH_SECONDS=1800 -DZIRCON_TOUCH_DIAG=2 -DZIRCON_XNU_TOUCH=1 >/dev/null
grep -aFq ' zircon_touch=' "$HERE/mtkloader.bin"
# Check the argument embedded in the image, not just the device tree's compile-time limit.
for count in 2 6; do
	build -DXNU_ROOT_UFS=1 -DXNU_CORES="$count" -DXNU_WATCH_SECONDS=1800 >/dev/null
	grep -aFq "root_apfs=ufs_xnusys cpus=$count buttons=3 " "$HERE/mtkloader.bin" || {
		echo "UFS loader did not request $count XNU cores" >&2
		exit 1
	}
done

if build -DXNU_ROOT_UFS=1 -DXNU_CORES=6 -DXNU_WATCH_SECONDS=1800 -DXNU_BOOT_CORE=0 >"$LOG" 2>&1; then
	echo 'UFS loader accepted CPU 0 as its XNU boot core' >&2
	exit 1
fi
grep -q 'UFS serving requires the XNU boot core to leave CPU 0 in the loader' "$LOG" || {
	cat "$LOG" >&2
	exit 1
}

if build -DXNU_ROOT_UFS=1 -DXNU_CORES=7 -DXNU_WATCH_SECONDS=1800 >"$LOG" 2>&1; then
	echo 'UFS loader accepted seven XNU cores while the watcher is enabled' >&2
	exit 1
fi
grep -q 'UFS serving requires CPU 0 and the watcher' "$LOG" || {
	cat "$LOG" >&2
	exit 1
}

build -DXNU_ROOT_UFS=1 -DXNU_CORES=6 -DXNU_WATCH_SECONDS=1800 >/dev/null
