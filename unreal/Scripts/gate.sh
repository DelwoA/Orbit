#!/bin/sh
# Runs one heavy command at a time, whoever asks, so this Mac stays usable. Everyone who works on Orbit goes through it.
# There are two queues: one for Unreal (compiling, the editor, the game) and one for Blender, which gets 4 threads.
# A command starts only when a quarter of the memory is free, or after half an hour: with 18 GB, memory runs out before the processor does.
# A script that is started through this gate keeps its turn for everything it starts, so a build and its pictures need not wait twice.
# Usage: Scripts/gate.sh <command> [arguments]
if [ "${1:-}" = --run ]; then
	shift
	tries=0
	while [ "$(memory_pressure | awk '/free percentage/ { print int($5) }')" -lt 25 ] && [ "$tries" -lt 180 ]; do
		tries=$((tries + 1))
		sleep 10
	done
	exec nice -n 10 "$@"
fi
case "$1" in
*[Bb]lender)
	COMMAND="$1"
	shift
	exec /usr/bin/lockf -k "${TMPDIR:-/tmp}/orbit-blender.lock" "$0" --run "$COMMAND" -t 4 "$@" ;;
esac
if [ -n "${ORBIT_MY_TURN:-}" ]; then exec "$@"; fi
export ORBIT_MY_TURN=1
exec /usr/bin/lockf -k "${TMPDIR:-/tmp}/orbit-heavy.lock" "$0" --run "$@"
