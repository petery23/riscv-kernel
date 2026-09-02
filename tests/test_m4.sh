#!/usr/bin/env bash
# Milestone 4: Sv39 paging demo prints "PAGING OK" (identity write/read
# through a fresh mapping matched) and "PAGE FAULT CAUGHT" (a deliberate
# fault on a not-present page was caught and recovered from in S-mode).
set -u
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

# See test_m1.sh: kmain.c is cumulative, so "KERNEL DONE" only appears
# after the entire chain through the latest milestone finishes.
bash tests/run.sh 20
OUT=build/out.txt

if grep -q -F "PAGING FAIL" "$OUT"; then
	echo "FAIL m4: output contains 'PAGING FAIL'"
	exit 1
fi
if ! grep -q -F "PAGING OK" "$OUT"; then
	echo "FAIL m4: 'PAGING OK' not found in $OUT"
	exit 1
fi
if ! grep -q -F "PAGE FAULT CAUGHT" "$OUT"; then
	echo "FAIL m4: 'PAGE FAULT CAUGHT' not found in $OUT"
	exit 1
fi
if ! grep -q -F "KERNEL DONE" "$OUT"; then
	echo "FAIL m4: 'KERNEL DONE' not found in $OUT"
	exit 1
fi

echo "PASS m4"
exit 0
