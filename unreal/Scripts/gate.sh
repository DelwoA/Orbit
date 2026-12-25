#!/bin/sh
# Runs one heavy command at a time, whoever asks, so this Mac stays usable. Everyone who works on Orbit goes through it.
# There are two queues: one for Unreal (compiling, the editor, the game) and one for Blender, which gets 4 threads.
# A command starts only when a quarter of the memory is free, or after half an hour: with 18 GB, memory runs out before the processor does.
# A script that is started through this gate keeps its turn for everything it starts, so a build and its pictures need not wait twice.
# Another project uses the queue for Unreal too, and lockf does not serve in order: after one job of Orbit, one of theirs that waits goes first.
# Usage: Scripts/gate.sh <command> [arguments]
DIR="${TMPDIR:-/tmp}"
DIR="${DIR%/}"
HEAVY="$DIR/orbit-heavy.lock"                    # the other project knows it by this name
NEXT="$DIR/orbit-heavy.next"                     # the process of the other project that goes first
LET_THEM=93                                      # the answer of a job that had the turn and gave it away

others() { ps -axo pid=,command= | awk -v dir="$DIR" '$2 ~ /lockf$/ && index($0, dir) && /orbit-heavy/ && /Western|Gun-REA/ { print $1 }'; }

wait_for_memory() {
	tries=0
	while [ "$(memory_pressure | awk '/free percentage/ { print int($5) }')" -lt 25 ] && [ "$tries" -lt 180 ]; do
		tries=$((tries + 1))
		sleep 10
	done
}

case "${1:-}" in
--run)
	shift
	wait_for_memory
	exec nice -n 10 "$@" ;;
--heavy)
	shift
	first=$(cat "$NEXT" 2>/dev/null)
	if [ -n "$first" ] && others | grep -qx "$first"; then exit $LET_THEM; fi
	rm -f "$NEXT"
	wait_for_memory
	status=0
	nice -n 10 "$@" || status=$?
	others | head -1 >"$NEXT"
	exit $status ;;
*[Bb]lender)
	COMMAND="$1"
	shift
	exec /usr/bin/lockf -k "$DIR/orbit-blender.lock" "$0" --run "$COMMAND" -t 4 "$@" ;;
esac
if [ -n "${ORBIT_MY_TURN:-}" ]; then exec "$@"; fi
export ORBIT_MY_TURN=1
while :; do
	status=0
	/usr/bin/lockf -k "$HEAVY" "$0" --heavy "$@" || status=$?
	[ $status -eq $LET_THEM ] || exit $status
	sleep 3
done
