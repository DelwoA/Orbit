# Sourced by every script: where the engine is, and how many jobs the Mac can take now.
UE_ROOT="${UE_ROOT:-/Volumes/T7-Shield/UnrealEngine/UE_5.9}"
HERE="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(cd "$HERE/.." && pwd)"
# Where the source is compiled, see stage.sh. With ORBIT_COMMIT=HEAD (or any commit) the source comes from that commit and is compiled in a place
# of its own, so what others are writing at the moment can neither stop that build nor get into its game.
STAGE="$PROJECT_DIR/../data/work/unreal/stage${ORBIT_COMMIT:+-commit}"
mkdir -p "$STAGE"
STAGE="$(cd "$STAGE" && pwd)"
PROJECT="$STAGE/Orbit.uproject"
EDITOR="$UE_ROOT/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
EDITOR_CMD="$UE_ROOT/Engine/Binaries/Mac/UnrealEditor-Cmd"
if [ ! -d "$UE_ROOT/Engine" ]; then
	echo "Unreal Engine is not at $UE_ROOT. Set UE_ROOT to its folder." >&2
	exit 2
fi
if [ -d /Volumes/T7-Shield/UnrealEngine/ZenData ]; then ZEN="UE-ZenDataPath=/Volumes/T7-Shield/UnrealEngine/ZenData"; else ZEN="ORBIT_NO_ZEN=1"; fi
# Leave room for whatever else the Mac is doing. JOBS overrides it.
if [ -z "${JOBS:-}" ]; then
	JOBS=$(($(sysctl -n hw.ncpu) - $(sysctl -n vm.loadavg | awk '{print int($2)}')))
	if [ "$JOBS" -lt 3 ]; then JOBS=3; fi
	if [ "$JOBS" -gt 8 ]; then JOBS=8; fi
fi
