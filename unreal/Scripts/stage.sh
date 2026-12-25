#!/bin/sh
# Copies the source to data/work/unreal/stage, without the parts that are still being written, and compiles it there. build.sh calls this
# inside the queue. Several people write at the same time, and a half finished file of one must not stop the others.
# Config, Shaders, Content and Saved are links, so a change to them needs no build.
set -eu
. "$(dirname "$0")/env.sh"
mkdir -p "$STAGE"
for name in Config Shaders Content Saved Platforms Plugins; do
	if [ -d "$PROJECT_DIR/$name" ] && [ ! -e "$STAGE/$name" ]; then ln -s "$PROJECT_DIR/$name" "$STAGE/$name"; fi
done
grep -v '^#' "$HERE/unfinished.txt" >"$STAGE/unfinished.txt"
rsync -a --delete --delete-excluded --exclude-from="$STAGE/unfinished.txt" "$PROJECT_DIR/Source/" "$STAGE/Source/"
rsync -a "$PROJECT_DIR/Orbit.uproject" "$STAGE/Orbit.uproject"
# xcodebuild fails without a standard input, so it gets an empty one.
exec "$UE_ROOT/Engine/Build/BatchFiles/Mac/Build.sh" "${1:-OrbitEditor}" Mac "${2:-Development}" -project="$STAGE/Orbit.uproject" \
	-architecture=arm64 -MaxParallelActions="$JOBS" -NoHotReload -NoUBA -WaitMutex </dev/null
