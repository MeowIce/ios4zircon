#!/usr/bin/env bash
# Build device/zircon/mtkloader/mtkloader.bin and, given a stock boot image, a chain-only boot_a.
#
#   script/build-loader.sh                 # loader only
#   script/build-loader.sh stock-boot.img  # + chain-only.img for fastboot flash boot_a
#
# Needs: clang, ld.lld (WSL: apt install clang lld; f15), the HakiOS tree for xnuloader/identity.h
# (HAKIOS_ROOT, default refs/hakios-xnu-kernel), python3 + lz4 (module or program) for the packer.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$PWD"
LOADER="$ROOT/device/zircon/mtkloader"
HAKIOS_ROOT="${HAKIOS_ROOT:-$ROOT/refs/hakios-xnu-kernel}"
[ -f "$HAKIOS_ROOT/xnuloader/identity.h" ] || {
	echo "build-loader: no $HAKIOS_ROOT/xnuloader/identity.h -- clone oosexgang/hakios-xnu-kernel (mtk) or set HAKIOS_ROOT" >&2
	exit 1
}
command -v clang >/dev/null || { echo "build-loader: no clang (WSL: apt-get install clang lld)" >&2; exit 1; }

HAKIOS_ROOT="$HAKIOS_ROOT" FONT="${FONT:-blank}" bash "$LOADER/build.sh"

[ $# -eq 0 ] && exit 0
STOCK="$1"
OUT="${2:-$ROOT/chain-only.img}"
python3 "$ROOT/device/zircon/tools/chainboot.py" "$STOCK" "$LOADER/mtkloader.bin" "$OUT"
echo "build-loader: $OUT ready (fastboot flash boot_a $OUT)"
