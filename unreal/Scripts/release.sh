#!/bin/bash
# Makes a release of Orbit from the app that package.sh made: signs it, has Apple check it (notarisation), packs it with its table, and tries the
# update out on the versions that players have. It publishes nothing, and ends with the command that does.
#
#   Scripts/release.sh             needs what release.sh of the Godot game needs: see "Release" in docs/building.md
#   Scripts/release.sh --dry-run   without the certificate, Apple and GitHub: signs for this Mac only, and does everything else
#
# The files that come out are named the way installed copies look for them. docs/unreal-release.md says what may never change.
set -euo pipefail
cd "$(dirname "$0")/../.."

IDENTITY="Developer ID Application: Arno & Co. LLC (FMS4W53T57)"
REPO=DelwoA/Orbit
OLDER=2                                        # so many published versions are updated for a try
LARGEST=$((2 * 1024 * 1024 * 1024))            # GitHub takes no file of 2 GiB or more
PACKAGE=${PACKAGE:-/Volumes/T7-Shield/Orbit/package}
APP=$PACKAGE/Orbit.app
TOOLS=unreal/Source/OrbitUpdate

stop() { echo "No release: $1" >&2; exit 1; }
info() { plutil -extract "$1" raw "$APP/Contents/Info.plist"; }
python() { uv run --quiet --no-project python -I "$@"; }

dry=
case "${1:-}" in
'') ;;
--dry-run) dry=1 IDENTITY=- ;;
*) stop "there is no option $1." ;;
esac

[[ -d $APP ]] || stop "there is no $APP. Run unreal/Scripts/package.sh first."
version=$(info CFBundleShortVersionString)
[[ $version =~ ^[0-9]+(\.[0-9]+){1,3}$ ]] || stop "\"$version\" is no version."
[[ $(info CFBundleIdentifier) == io.github.delwoa.orbit && $(info CFBundleExecutable) == Orbit ]] || stop "installed copies would not know this app: its identifier or its program has another name."
[[ -x $APP/Contents/Helpers/OrbitUpdater ]] || stop "the app has no OrbitUpdater, so it could never be updated."
macos=$(info LSMinimumSystemVersion)
not_on=$(plutil -extract OrbitNotOn json -o - "$APP/Contents/Info.plist" | python -c 'import json, sys; print(",".join(json.load(sys.stdin)))')
[[ -n $macos && -n $not_on ]] || stop "the app does not say which Macs it is for."
commit=$(info OrbitMadeFrom)
if [[ -z $dry ]]; then
	[[ $commit =~ ^[0-9a-f]{40}$ ]] || stop "the app was made from: $commit. A release is made from a commit: ORBIT_COMMIT=HEAD unreal/Scripts/package.sh"
	security find-identity -v -p codesigning | grep -F "$IDENTITY" >/dev/null || stop "the certificate \"$IDENTITY\" is not on this Mac."
	xcrun notarytool history --keychain-profile orbit >/dev/null 2>&1 || stop "Apple does not accept the login saved as \"orbit\", or cannot be reached."
fi

out=$PACKAGE/release
work=$PACKAGE/work                             # beside the rest, because this takes several times the size of the app
rm -rf "$work"
mkdir -p "$work" "$out"
server=
finish() {
	[[ -z $server ]] || kill "$server" 2>/dev/null || true
	rm -rf "$work"
}
trap finish EXIT

echo "Signing Orbit $version"
sign=(codesign --force --options runtime --sign "$IDENTITY")
[[ -n $dry ]] || sign+=(--timestamp)
# From the inside out: the seal of the app holds the signatures of everything in it. No entitlements at all, so the hardened runtime allows nothing extra.
inside=()
while IFS= read -r -d '' f; do
	[[ $(file -b "$f") != *Mach-O* || $f == "$APP/Contents/MacOS/Orbit" ]] || inside+=("$f")
done < <(find "$APP/Contents" -type f \( -perm +111 -o -name '*.dylib' -o -name '*.so' \) -print0)
for f in "${inside[@]}"; do
	case "$f" in
	*/Contents/Helpers/OrbitUpdater) "${sign[@]}" --identifier io.github.delwoa.orbit.updater "$f" ;;
	*) "${sign[@]}" "$f" ;;
	esac
done
while IFS= read -r -d '' f; do "${sign[@]}" "$f"; done < <(find "$APP/Contents" -depth -type d \( -name '*.framework' -o -name '*.bundle' -o -name '*.app' -o -name '*.xpc' \) -print0)
"${sign[@]}" "$APP"
codesign --verify --deep --strict "$APP"
for f in "${inside[@]}" "$APP"; do
	rights=$(codesign -d --entitlements - --xml "$f" 2>/dev/null || true)
	[[ -z $rights ]] || stop "$f has entitlements, and it needs none: $rights"
	codesign -d -v "$f" 2>&1 | grep -E '^CodeDirectory .*runtime' >/dev/null || stop "$f has no hardened runtime."
	[[ -n $dry ]] || codesign -d -vv "$f" 2>&1 | grep -x "TeamIdentifier=FMS4W53T57" >/dev/null || stop "$f is not signed by us."
done

if [[ -z $dry ]]; then
	echo "Waiting for Apple's check"
	ditto -c -k --keepParent "$APP" "$work/check.zip"
	xcrun notarytool submit "$work/check.zip" --keychain-profile orbit --wait --output-format json >"$work/answer.json" || true
	if [[ $(plutil -extract status raw "$work/answer.json" 2>/dev/null) != Accepted ]]; then
		cat "$work/answer.json"
		if id=$(plutil -extract id raw "$work/answer.json" 2>/dev/null); then xcrun notarytool log "$id" --keychain-profile orbit; fi
		stop "Apple did not accept the app."
	fi
	rm "$work/check.zip"
	xcrun stapler staple -q "$APP"               # Apple's answer travels with the app, so it opens without internet too
fi

echo "Packing"
name=Orbit-$version-macOS-arm64
mkdir "$work/Orbit"
cp -cR "$APP" CREDITS.md LICENSE LICENCES.txt "$work/Orbit/"
(cd "$work" && zip -qryX "$name.zip" Orbit)
rm -rf "$work/Orbit"
size=$(stat -f %z "$work/$name.zip")
[[ $size -lt $LARGEST ]] || stop "the zip has $size bytes, and GitHub takes no file of 2 GiB or more."
python "$TOOLS/Tools/table.py" "$work/$name.zip" "$version" "$macos" "$not_on" >"$work/$name.json"

# The way it reaches a player: unpacked, with the mark a browser leaves.
ditto -x -k "$work/$name.zip" "$work/player"
diff -r "$APP" "$work/player/Orbit/Orbit.app" >/dev/null || stop "the app is another one after packing."
codesign --verify --deep --strict "$work/player/Orbit/Orbit.app"
if [[ -z $dry ]]; then
	xattr -w com.apple.quarantine "0081;00000000;Safari;" "$work/player/Orbit/Orbit.app"
	spctl --assess --type execute -vv "$work/player/Orbit/Orbit.app" 2>&1 | grep "source=Notarized Developer ID" >/dev/null || stop "macOS would block the packed app."
fi
rm -rf "$work/player"
rm -f "$out"/Orbit-*
mv "$work/$name.zip" "$work/$name.json" "$out/"

# ---- The update, from the versions that players have ----

# GitHub's list as it will be, and the files under v<version>/.
mkdir -p "$work/web/v$version"
ln "$out/$name".* "$work/web/v$version/"
sum() { shasum -a 256 "$1" | cut -d' ' -f1; }
asset() { echo "{\"name\": \"${1##*/}\", \"size\": $(stat -f %z "$1"), \"browser_download_url\": \"file://$1\", \"digest\": \"sha256:$(sum "$1")\"}"; }
echo "[{\"tag_name\": \"v$version\", \"body\": \"A rehearsal.\", \"assets\": [$(asset "$out/$name.zip"), $(asset "$out/$name.json")]}]" >"$work/web/releases.json"

rehearse() {                                   # <version> <its zip>
	local old=$1 app=$work/old/Orbit/Orbit.app folder=$work/folder now
	rm -rf "$work/old" "$folder"
	ditto -x -k "$2" "$work/old"
	if [[ -f $app/Contents/Resources/install.sh ]]; then
		echo "Updating $old, which is made with Godot. Quit Orbit if it is open"
		ORBIT_RELEASES="file://$work/web/releases.json" bash "$app/Contents/Resources/install.sh" --update "$app" "$folder" || true
		now=$(cat "$folder/status")
		case $now in
		"newest $version") ;;
		"found $version "*)
			# From 0.2.4 on: everything is downloaded and checked, but the exchange waits for Restart, because it watches the new version start.
			echo "It downloaded and checked $version. Try Restart by hand, with a copy of $old"
			return ;;
		*) stop "the update from $old does not work: $now" ;;
		esac
	else
		echo "Updating $old"
		if [[ -z $server ]]; then
			python3 -I "$TOOLS/Tests/server.py" "$work/web" &              # by itself: uv or a function would stay between it and the number to end it
			server=$!
			for _ in {1..100}; do [[ ! -f $work/web/port ]] || break; sleep 0.1; done
		fi
		# Its own helper downloads and checks. The exchange itself would start the game, and the tests of OrbitUpdate try that out.
		"$app/Contents/Helpers/OrbitUpdater" get "$app" "$folder" --from "http://127.0.0.1:$(cat "$work/web/port")" || stop "the update from $old does not work: $(cat "$folder/status")"
		echo "It downloaded $(sed -n 's/^.* \([0-9]*\) of [0-9]* bytes, .*/\1/p' "$folder/log.txt" | tail -1) of $size bytes"
		app=$folder/ready/Orbit.app
	fi
	diff -r "$app" "$APP" >/dev/null || stop "the update from $old does not give the same app."
}

if [[ -z $dry ]]; then
	# All of the last hundred: a repair of an old version can be the newest by date.
	curl -fsSL "https://api.github.com/repos/$REPO/releases?per_page=100" -o "$work/releases.json" || stop "GitHub did not say which versions there are."
	published=()
	for ((i = 0; ; i++)); do
		old=$(plutil -extract "$i.tag_name" raw -o - "$work/releases.json" 2>/dev/null) || break
		old=${old#v}
		[[ $old =~ ^[0-9]+(\.[0-9]+)*$ ]] || stop "GitHub has a release with the name \"$old\"."
		[[ $old != "$version" ]] || stop "version $version is published already. Raise ProjectVersion in unreal/Config/DefaultGame.ini."
		[[ $(printf '%s\n' "$old" "$version" | sort -V | tail -1) == "$version" ]] || stop "version $old is published and newer than $version."
		published+=("$old")
	done
	mkdir -p "$PACKAGE/published"
	tried=0
	while read -r old; do
		[[ -n $old && $tried -lt $OLDER ]] || break
		old_name=Orbit-$old-macOS-arm64.zip old_zip=$PACKAGE/published/Orbit-$old-macOS-arm64.zip
		old_sum=$(python -c 'import json, sys; print(next((a["digest"][7:] for r in json.load(open(sys.argv[1])) for a in r["assets"] if a["name"] == sys.argv[2]), ""))' "$work/releases.json" "$old_name")
		[[ -n $old_sum ]] || continue
		is_here() { [[ -f $old_zip && $(sum "$old_zip") == "$old_sum" ]]; }
		is_here || curl -fL --progress-bar "https://github.com/$REPO/releases/download/v$old/$old_name" -o "$old_zip"
		is_here || stop "version $old could not be downloaded."
		rehearse "$old" "$old_zip" </dev/null
		tried=$((tried + 1))
	done < <(printf '%s\n' "${published[@]:-}" | sort -rV)
	[[ $tried -gt 0 ]] || stop "there was no published version to try the update with."
fi

echo "Ready, and nothing is published:"
shasum -a 256 "$out/$name.zip" "$out/$name.json"
if [[ -n $dry ]]; then
	echo "This was a dry run: these files are signed for this Mac only and must not be published."
	exit
fi
echo "The first sentence of the notes is what players read in the game. Both files belong to the release, and copies in the game look for both."
echo "To publish, when the owner says so: gh release create v$version --repo $REPO --target $commit --prerelease --title 'Orbit $version' --notes-file <notes.md> '$out/$name.zip' '$out/$name.json'"
