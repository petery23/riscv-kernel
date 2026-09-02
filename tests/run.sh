#!/usr/bin/env bash
# Builds the kernel, boots it in QEMU under a timeout, and captures all
# serial output to build/out.txt. Always exits 0 (even on a QEMU timeout
# kill) -- pass/fail is decided by the per-milestone test_mN.sh scripts
# that inspect build/out.txt.
set -u

SECS="${1:-4}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

mkdir -p build
make >build/build.log 2>&1

timeout "$SECS" qemu-system-riscv64 \
	-machine virt -nographic -bios none -m 128M \
	-kernel build/kernel.elf >build/out.txt 2>&1

exit 0
