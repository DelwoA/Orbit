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
FROM="$PROJECT_DIR"
if [ -n "${ORBIT_COMMIT:-}" ]; then
	FROM="$STAGE/commit/unreal"
	rm -rf "$STAGE/commit"
	mkdir "$STAGE/commit"
	git -C "$PROJECT_DIR/.." archive "$ORBIT_COMMIT" unreal/Source unreal/Orbit.uproject unreal/Scripts/unfinished.txt | tar -x -C "$STAGE/commit"
fi
grep -v '^#' "$FROM/Scripts/unfinished.txt" >"$STAGE/unfinished.txt" || true          # nothing left is no mistake
# By content, and never with the times of the originals: a header that somebody saves while a compile runs would arrive with a time older than the
# object made from the version before it, and would never be compiled again. Two files then disagree about a struct, and the game crashes anywhere.
rsync -rlpc --delete --delete-excluded --exclude-from="$STAGE/unfinished.txt" "$FROM/Source/" "$STAGE/Source/"
rsync -lpc "$FROM/Orbit.uproject" "$STAGE/Orbit.uproject"
# xcodebuild fails without a standard input, so it gets an empty one.
exec "$UE_ROOT/Engine/Build/BatchFiles/Mac/Build.sh" "${1:-OrbitEditor}" Mac "${2:-Development}" -project="$STAGE/Orbit.uproject" \
	-architecture=arm64 -MaxParallelActions="$JOBS" -NoHotReload -NoUBA -WaitMutex </dev/null
