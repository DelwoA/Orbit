#!/bin/sh
# Visits places, takes pictures and measures frame times. Usage: Scripts/tour.sh <tour.json> <output folder> [more arguments for the game]
# The format of the file is described in Source/Orbit/Public/OrbitTour.h.
set -eu
. "$(dirname "$0")/env.sh"
TOUR="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
mkdir -p "$2"
OUT="$(cd "$2" && pwd)"
shift 2
LOG="$OUT/log.txt"
status=0
env "$ZEN" "$HERE/gate.sh" "$EDITOR" "$PROJECT" -game -windowed -ResX="${RESX:-1600}" -ResY="${RESY:-900}" -ForceRes -nosplash -nosound -unattended \
	-NoVSync -tour="$TOUR" -out="$OUT" -abslog="$LOG" "$@" </dev/null >/dev/null 2>&1 || status=$?
grep -E 'LogOrbit|Fatal|Error: |Ensure|Assert' "$LOG" | cut -c1-300 | tail -30
exit $status
