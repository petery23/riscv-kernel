#!/usr/bin/env bash
# Milestone 1: kernel boots, prints "Hello from kernel", then "KERNEL DONE".
set -u
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

# kmain.c is cumulative (every milestone's demo runs in one boot, ending
# in a single final "KERNEL DONE" - see kmain.c's header comment), so
# even m1's own check has to wait for the entire chain through the
# latest milestone to finish. 20s comfortably covers that through m5's
# scheduler demo (measured ~8s) with room for m6.
bash tests/run.sh 20
OUT=build/out.txt

hello_line=$(grep -n -m1 -F "Hello from kernel" "$OUT" | cut -d: -f1)
done_line=$(grep -n -m1 -F "KERNEL DONE" "$OUT" | cut -d: -f1)

if [ -z "$hello_line" ]; then
	echo "FAIL m1: 'Hello from kernel' not found in $OUT"
	exit 1
fi
if [ -z "$done_line" ]; then
	echo "FAIL m1: 'KERNEL DONE' not found in $OUT"
	exit 1
fi
if [ "$done_line" -le "$hello_line" ]; then
	echo "FAIL m1: 'KERNEL DONE' did not appear after 'Hello from kernel'"
	exit 1
fi

echo "PASS m1"
exit 0
