#!/usr/bin/env bash
# Milestone 3: pmm demo prints three free counts (A before, B after
# allocating 100, C after freeing them) tagged PMM_A/PMM_B/PMM_C, and an
# "allocate until NULL" count tagged PMM_D. Checks A-B==100, C==A, D==A.
set -u
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

# See test_m1.sh: kmain.c is cumulative, so this has to wait out later
# milestones' demos too, not just m3's own.
bash tests/run.sh 20
OUT=build/out.txt

A=$(grep -m1 -oP '(?<=^PMM_A )\d+' "$OUT")
B=$(grep -m1 -oP '(?<=^PMM_B )\d+' "$OUT")
C=$(grep -m1 -oP '(?<=^PMM_C )\d+' "$OUT")
D=$(grep -m1 -oP '(?<=^PMM_D )\d+' "$OUT")

if [ -z "$A" ] || [ -z "$B" ] || [ -z "$C" ] || [ -z "$D" ]; then
	echo "FAIL m3: could not parse PMM_A/PMM_B/PMM_C/PMM_D from $OUT"
	exit 1
fi

if grep -q -F "PMM ERROR" "$OUT"; then
	echo "FAIL m3: output contains 'PMM ERROR' (misaligned allocation)"
	exit 1
fi

if [ $((A - B)) -ne 100 ]; then
	echo "FAIL m3: A-B != 100 (A=$A B=$B)"
	exit 1
fi
if [ "$C" -ne "$A" ]; then
	echo "FAIL m3: C != A (A=$A C=$C)"
	exit 1
fi
if [ "$D" -ne "$A" ]; then
	echo "FAIL m3: allocate-until-null count D != A (A=$A D=$D)"
	exit 1
fi

echo "PASS m3"
exit 0
