#!/usr/bin/env bash
# Milestone 2: timer interrupts fire "tick 1".."tick 10" in order, then
# "KERNEL DONE", with no exception/panic anywhere in the output.
set -u
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

# See test_m1.sh: kmain.c is cumulative, so "KERNEL DONE" only appears
# after the entire chain through the latest milestone finishes.
bash tests/run.sh 20
OUT=build/out.txt

prev_line=0
for n in $(seq 1 10); do
	line=$(grep -n -m1 -F -x "tick $n" "$OUT" | cut -d: -f1)
	if [ -z "$line" ]; then
		echo "FAIL m2: 'tick $n' not found in $OUT"
		exit 1
	fi
	if [ "$line" -le "$prev_line" ]; then
		echo "FAIL m2: 'tick $n' out of order in $OUT"
		exit 1
	fi
	prev_line=$line
done

done_line=$(grep -n -m1 -F "KERNEL DONE" "$OUT" | cut -d: -f1)
if [ -z "$done_line" ]; then
	echo "FAIL m2: 'KERNEL DONE' not found in $OUT"
	exit 1
fi
if [ "$done_line" -le "$prev_line" ]; then
	echo "FAIL m2: 'KERNEL DONE' did not appear after 'tick 10'"
	exit 1
fi

if grep -q -iE '\b(exception|panic)\b' "$OUT"; then
	echo "FAIL m2: output contains 'exception' or 'panic'"
	exit 1
fi

echo "PASS m2"
exit 0
