#!/bin/bash
# Tests the helper that updates the game, with small stand-ins for the app and a stand-in for GitHub on this Mac. Nothing leaves this Mac, and
# nothing outside a temporary folder is changed. It opens the stand-ins, which have no window.
#   Source/OrbitUpdate/Tests/run.sh [part of a name]
set -euo pipefail
cd "$(dirname "$0")/../../.."
out=${ORBIT_TEST_OUT:-Intermediate/CoreTests/updater}
mkdir -p "$out"
out=$(cd "$out" && pwd)
flags=(-std=c++20 -O1 -g -fobjc-arc -mmacosx-version-min=14.0 -Wall -Wextra -Wshadow -Wconversion -Wno-sign-conversion -Werror
	-fsanitize=address,undefined -fno-sanitize-recover=undefined
	-ISource/OrbitCore/Public -ISource/OrbitUpdate/Helper -ITests/Core)
objects=()
for f in Source/OrbitUpdate/Helper/*.mm Source/OrbitCore/Private/Update*.cpp Source/OrbitUpdate/Tests/test_helper.mm; do
	o=$out/$(basename "$f").o
	objects+=("$o")
	if [[ ! -e $o || -n $(find "$f" Source/OrbitUpdate/Helper Source/OrbitCore/Public/OrbitCore/Update*.h Tests/Core/check.h Tests/Core/test_update_help.h -name '*.h' -newer "$o") || $f -nt $o ]]; then
		clang++ "${flags[@]}" -c "$f" -o "$o" &
		[[ $(jobs -r | wc -l) -lt 2 ]] || wait
	fi
done
wait
libraries=(-framework Foundation -framework AppKit -framework Security -lz)
tests=()
for o in "${objects[@]}"; do [[ $o == */main.mm.o ]] || tests+=("$o"); done
clang++ -fsanitize=address,undefined "${tests[@]}" "${libraries[@]}" -o "$out/run"
program=()
for o in "${objects[@]}"; do [[ $o == */test_helper.mm.o ]] || program+=("$o"); done
clang++ -fsanitize=address,undefined "${program[@]}" "${libraries[@]}" -o "$out/OrbitUpdater"
clang -O1 -fobjc-arc -mmacosx-version-min=14.0 -framework AppKit Source/OrbitUpdate/Tests/stand_in.m -o "$out/stand_in"

box=$(mktemp -d "${TMPDIR:-/tmp}/orbit-update-test.XXXXXX")
box=$(cd "$box" && pwd -P)
finish() {
	pkill -f "$box/" 2>/dev/null || true
	local image register=/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister
	for image in "$box"/*/disks/*; do [[ ! -d $image ]] || hdiutil detach -quiet -force "$image" || true; done
	find "$box" -name Orbit.app -maxdepth 7 -exec "$register" -u {} \; 2>/dev/null || true
	chmod -R u+w "$box" 2>/dev/null || true
	rm -rf "$box"
}
trap finish EXIT
# Four parts side by side, each with its own folder and its own stand-in for GitHub. Most of the time is waiting.
export ORBIT_TOOLS=$PWD/Source/OrbitUpdate ORBIT_OUT=$out
parts=4 jobs=()
for ((i = 0; i < parts; i++)); do
	mkdir "$box/$i"
	ORBIT_BOX=$box/$i "$out/run" --part "$i" "$parts" "$@" >"$box/$i.txt" 2>&1 &
	jobs+=("$!")
done
failed=0
for ((i = 0; i < parts; i++)); do
	wait "${jobs[i]}" || failed=1
	cat "$box/$i.txt"
done
exit "$failed"
