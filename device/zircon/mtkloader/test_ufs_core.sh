#!/bin/bash
set -euo pipefail

HERE="$(cd -- "$(dirname -- "$0")" && pwd)"
HAKIOS_ROOT="${HAKIOS_ROOT:-$(cd -- "$HERE/../../../refs/hakios-xnu-kernel" && pwd)}"
LOG="$(mktemp)"
trap 'rm -f "$LOG"' EXIT

build() {
	HAKIOS_ROOT="$HAKIOS_ROOT" bash "$HERE/build.sh" "$@"
}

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
