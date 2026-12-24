#!/bin/bash
# Builds Orbit, signs it, has Apple check it (notarisation) and packs it for the Releases page. It publishes nothing.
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
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

echo "Building"
rm -rf "$APP"
mkdir -p build
godot --headless --path game --export-release "macOS" "../$APP" >"$work/build.log" 2>&1 || { tail -20 "$work/build.log"; stop "the build failed."; }
[[ -d $APP ]] || { tail -20 "$work/build.log"; stop "the build made no app."; }
version=$(plutil -extract CFBundleShortVersionString raw "$APP/Contents/Info.plist")
zip=build/Orbit-$version-macOS-arm64.zip
rm -f "$zip"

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
echo "Ready: $zip"
shasum -a 256 "$zip"
