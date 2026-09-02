#!/usr/bin/env bash
# Milestone 5: 3 round-robin tasks each print "task <id>" at least 5 times,
# preempted by the timer so no task prints 6+ times in a row, then
# "SCHED DONE" appears.
set -u
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

# See test_m1.sh: kmain.c is cumulative, so this has to wait out later
# milestones' demos too, not just m5's own; m5's scheduler demo alone
# measured ~8s here.
bash tests/run.sh 20
OUT=build/out.txt

mapfile -t lines < <(grep -oE '^task [1-3]$' "$OUT")

if [ "${#lines[@]}" -eq 0 ]; then
	echo "FAIL m5: no 'task N' lines found in $OUT"
	exit 1
fi

for id in 1 2 3; do
	count=$(printf '%s\n' "${lines[@]}" | grep -c -x "task $id")
	if [ "$count" -lt 5 ]; then
		echo "FAIL m5: task $id printed only $count times (need >=5)"
		exit 1
	fi
done

run=1
prev=""
for l in "${lines[@]}"; do
	if [ "$l" == "$prev" ]; then
		run=$((run + 1))
		if [ "$run" -ge 6 ]; then
			echo "FAIL m5: found 6+ consecutive '$l' lines (not preempted)"
			exit 1
		fi
	else
		run=1
		prev="$l"
	fi
done

if ! grep -q -F "SCHED DONE" "$OUT"; then
	echo "FAIL m5: 'SCHED DONE' not found in $OUT"
	exit 1
fi

echo "PASS m5"
exit 0
