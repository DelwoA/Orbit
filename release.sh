#!/bin/bash
# Builds Orbit, signs it, has Apple check it (notarisation) and packs it for the Releases page, together with a small update from each of the
# last versions. It publishes nothing, and ends with the command that does.
#
#   ./release.sh
#
# Needs, once per Mac: the "Developer ID Application: Arno & Co. LLC" certificate with its key in the login keychain, and a login for Apple's
# check, saved with: xcrun notarytool store-credentials orbit --apple-id <email> --team-id FMS4W53T57
# The version number is in game/project.godot and game/export_presets.cfg.

set -euo pipefail
cd "$(dirname "$0")"

IDENTITY="Developer ID Application: Arno & Co. LLC (FMS4W53T57)"
APP=build/Orbit.app

stop() {
	echo "No release: $1" >&2
	exit 1
}

security find-identity -v -p codesigning | grep -F "$IDENTITY" >/dev/null || stop "the certificate \"$IDENTITY\" is not on this Mac."
xcrun notarytool history --keychain-profile orbit >/dev/null 2>&1 || stop "Apple does not accept the login saved as \"orbit\", or cannot be reached."
# Without these sheets, which are not in git, Godot builds a game with bare walls and boards and says nothing.
for sheet in ground_color ground_nra wall_color wall_nra signs rooms tree_color tree_normal far_color far_normal; do
	[[ -s game/assets/arrays/$sheet.png ]] || stop "game/assets/arrays/$sheet.png is missing. Make the sheets first: cd pipeline && uv run python pack_assets.py"
done
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

echo "Building"
rm -rf "$APP"
mkdir -p build
godot --headless --path game --export-release "macOS" "../$APP" >"$work/build.log" 2>&1 || { tail -20 "$work/build.log"; stop "the build failed."; }
[[ -d $APP ]] || { tail -20 "$work/build.log"; stop "the build made no app."; }
version=$(plutil -extract CFBundleShortVersionString raw "$APP/Contents/Info.plist")
zip=build/Orbit-$version-macOS-arm64.zip
rm -f "$zip" build/Orbit-"$version"-from-*.zip
cp install.sh "$APP/Contents/Resources/"                                    # the game updates itself with it

echo "Signing Orbit $version"
codesign --force --timestamp --options runtime --sign "$IDENTITY" "$APP"
codesign --verify --deep --strict "$APP"

echo "Waiting for Apple's check"
ditto -c -k --keepParent "$APP" "$work/check.zip"
xcrun notarytool submit "$work/check.zip" --keychain-profile orbit --wait --output-format json >"$work/answer.json" || true
if [[ $(plutil -extract status raw "$work/answer.json" 2>/dev/null) != Accepted ]]; then
	cat "$work/answer.json"
	if id=$(plutil -extract id raw "$work/answer.json" 2>/dev/null); then xcrun notarytool log "$id" --keychain-profile orbit; fi
	stop "Apple did not accept the app."
fi
xcrun stapler staple -q "$APP"                                              # Apple's answer travels with the app, so it opens without internet too

echo "Packing"
mkdir "$work/Orbit"
cp -R "$APP" CREDITS.md LICENSE LICENCES.txt "$work/Orbit/"
(cd "$work" && zip -qryX Orbit.zip Orbit)

# The way it reaches a player: unpacked, with the mark a browser leaves.
ditto -x -k "$work/Orbit.zip" "$work/player"
xattr -w com.apple.quarantine "0081;00000000;Safari;" "$work/player/Orbit/Orbit.app"
spctl --assess --type execute -vv "$work/player/Orbit/Orbit.app" 2>&1 | grep "source=Notarized Developer ID" >/dev/null || stop "macOS would block the packed app."

mv "$work/Orbit.zip" "$zip"

# For the players of the last three versions: only what changed. Each one is tried out by the updater inside that older version.
FIRST=0.2.2                                                                 # versions before it cannot update themselves
files=("$zip")
curl -fsSL "https://api.github.com/repos/DelwoA/Orbit/releases?per_page=3" -o "$work/releases.json" || stop "GitHub did not say which versions there are."
for i in 0 1 2; do
	old=$(plutil -extract "$i.tag_name" raw -o - "$work/releases.json" 2>/dev/null) || break
	old=${old#v}
	[[ $old != "$version" && $(printf '%s\n' "$FIRST" "$old" | sort -V | head -1) == "$FIRST" ]] || continue
	echo "Making the small update from $old. Quit Orbit if it is open"
	old_zip=Orbit-$old-macOS-arm64.zip
	sum=$(uv run --quiet --no-project python -c 'import json, sys; print(next(a["digest"][7:] for r in json.load(open(sys.argv[1])) for a in r["assets"] if a["name"] == sys.argv[2]))' "$work/releases.json" "$old_zip")
	published() { echo "$sum  build/$old_zip" | shasum -a 256 -c - >/dev/null 2>&1; }    # the file here can be another build of that version
	published || curl -fL --progress-bar "https://github.com/DelwoA/Orbit/releases/download/v$old/$old_zip" -o "build/$old_zip"
	published || stop "version $old could not be downloaded."
	ditto -x -k "build/$old_zip" "$work/$old"
	app=$work/$old/Orbit/Orbit.app
	mkdir -p "$work/small-$old/Orbit"
	cp -cR "$APP" "$work/small-$old/Orbit/"
	rm "$work/small-$old/Orbit/Orbit.app/Contents/Resources/Orbit.pck"
	uv run --quiet --no-project python pipeline/small_update.py "$app/Contents/Resources/Orbit.pck" "$APP/Contents/Resources/Orbit.pck" "$work/small-$old/Orbit"
	small=build/Orbit-$version-from-$old.zip
	(cd "$work/small-$old" && zip -qryX small.zip Orbit)
	mv "$work/small-$old/small.zip" "$small"

	echo "[{\"tag_name\": \"v$version\", \"assets\": [{\"name\": \"${small##*/}\", \"size\": $(stat -f %z "$small"), \"browser_download_url\": \"file://$PWD/$small\", \"digest\": \"sha256:$(shasum -a 256 "$small" | cut -d' ' -f1)\"}]}]" >"$work/rehearsal.json"
	ORBIT_RELEASES="file://$work/rehearsal.json" bash "$app/Contents/Resources/install.sh" --update "$app" "$work/player-$old" || true
	[[ $(cat "$work/player-$old/status") == "newest $version" ]] || stop "the update from $old does not work: $(cat "$work/player-$old/status")"
	diff -r "$app" "$APP" >/dev/null || stop "the update from $old does not give the same app."
	files+=("$small")
	rm -rf "${work:?}/$old" "$work/small-$old" "$work/player-$old"
done

echo "Ready:"
shasum -a 256 "${files[@]}"
echo "To publish all of it: gh release create v$version --prerelease --title 'Orbit $version' --notes-file <notes.md> ${files[*]}"
