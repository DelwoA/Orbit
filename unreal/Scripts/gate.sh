#!/bin/sh
# Runs one heavy command at a time, whoever asks: compiling Unreal, the editor, Blender. Everyone who works on Orbit goes through
# it, so this Mac stays usable. Usage: Scripts/gate.sh <command> [arguments]
LOCK="${TMPDIR:-/tmp}/orbit-heavy.lock"
exec /usr/bin/lockf -k "$LOCK" nice -n 10 "$@"
