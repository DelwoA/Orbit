#!/bin/sh
# Builds Source/OrbitCore with clang alone and runs the tests in Tests/Core. An argument picks the tests whose name contains it.
# Only changed files are compiled again. While several people work at once, ORBIT_ONLY="building kit" leaves out every file whose
# name has none of these words (small letters), and ORBIT_TEST_OUT gives each their own folder.
set -eu
cd "$(dirname "$0")/.."
OUT="${ORBIT_TEST_OUT:-Intermediate/CoreTests}"
mkdir -p "$OUT"
FLAGS="-std=c++20 -O1 -g -Wall -Wextra -Wshadow -Wconversion -Wno-sign-conversion -Werror -fsanitize=address,undefined -fno-sanitize-recover=undefined -ISource/OrbitCore/Public -ISource/OrbitCore/Private -ITests/Core"
objects=""
jobs=0
for f in Source/OrbitCore/Private/*.cpp Tests/Core/*.cpp; do
	[ "$(basename "$f")" = OrbitCoreModule.cpp ] && continue
	if [ -n "${ORBIT_ONLY:-}" ]; then
		small=$(basename "$f" | tr '[:upper:]' '[:lower:]')
		wanted=
		for word in chunk main $ORBIT_ONLY; do case "$small" in *"$word"*) wanted=1 ;; esac; done
		[ -n "$wanted" ] || continue
	fi
	o="$OUT/$(basename "$f" .cpp).o"
	objects="$objects $o"
	if [ ! -f "$o" ] || [ ! -f "$o.d" ] || [ -n "$(sed -e 's/^[^:]*://' -e 's/\\$//' "$o.d" | tr ' ' '\n' | sed '/^$/d' | while read -r d; do [ "$d" -nt "$o" ] || [ ! -e "$d" ] && echo old; done | head -1)" ]; then
		rm -f "$o"
		clang++ $FLAGS -MMD -MF "$o.d" -c "$f" -o "$o" &
		jobs=$((jobs + 1))
		[ $((jobs % 4)) -eq 0 ] && wait
	fi
done
wait
clang++ -fsanitize=address,undefined $objects -lz -o "$OUT/run"
"$OUT/run" "$@"
