#!/bin/sh
# Runs one of the scripts in Scripts/content inside the editor, without a window. Usage: Scripts/python.sh <name.py> [arguments]
set -eu
. "$(dirname "$0")/env.sh"
SCRIPT="$HERE/content/$1"
shift
LOG="$PROJECT_DIR/Saved/Logs/content.log"
mkdir -p "$(dirname "$LOG")"
status=0
# The log is opened behind the gate, so a job that waits does not empty the log of the one that runs.
env "$ZEN" UE_PYTHONPATH="$HERE/content" "$HERE/gate.sh" /bin/sh -c 'LOG="$1"; shift; exec "$@" </dev/null >"$LOG" 2>&1' log "$LOG" \
	"$EDITOR_CMD" "$PROJECT" -run=pythonscript -script="$SCRIPT $*" -AllowCommandletRendering -unattended -nosplash -nosound -stdout -FullStdOutLogOutput || status=$?
grep -a -E 'LogPython|LogOrbit|Error:|Fatal' "$LOG" | grep -v 'LogPython: Display: Python\|interpreter shutdown\|resource cleanup\|OrbitWorld' | cut -c1-400 | tail -60
exit $status
