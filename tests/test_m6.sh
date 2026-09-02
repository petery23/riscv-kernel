#!/usr/bin/env bash
# Milestone 6: 5 short-lived tasks each print "spawned <id>" then
# "exiting <id>"; pmm free count before spawning equals free count after
# all have exited (tagged PMM_LIFECYCLE_BEFORE/PMM_LIFECYCLE_AFTER); then
# "LIFECYCLE OK".
set -u
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

# See test_m1.sh: kmain.c is cumulative.
bash tests/run.sh 20
OUT=build/out.txt

for id in 1 2 3 4 5; do
	if ! grep -q -x "spawned $id" "$OUT"; then
		echo "FAIL m6: 'spawned $id' not found in $OUT"
		exit 1
	fi
	if ! grep -q -x "exiting $id" "$OUT"; then
		echo "FAIL m6: 'exiting $id' not found in $OUT"
		exit 1
	fi
done

BEFORE=$(grep -m1 -oP '(?<=^PMM_LIFECYCLE_BEFORE )\d+' "$OUT")
AFTER=$(grep -m1 -oP '(?<=^PMM_LIFECYCLE_AFTER )\d+' "$OUT")

if [ -z "$BEFORE" ] || [ -z "$AFTER" ]; then
	echo "FAIL m6: could not parse PMM_LIFECYCLE_BEFORE/AFTER from $OUT"
	exit 1
fi
if [ "$BEFORE" -ne "$AFTER" ]; then
	echo "FAIL m6: pmm free count changed (before=$BEFORE after=$AFTER)"
	exit 1
fi

if ! grep -q -F "LIFECYCLE OK" "$OUT"; then
	echo "FAIL m6: 'LIFECYCLE OK' not found in $OUT"
	exit 1
fi

echo "PASS m6"
exit 0
