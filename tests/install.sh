#!/bin/bash
# Tests install.sh with a small stand-in for the app. Nothing is downloaded and nothing outside a temporary folder changes.
#   bash tests/install.sh

set -uo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
box=$(mktemp -d)
trap 'chmod -R u+w "$box"; rm -rf "$box"' EXIT
export box
failed=0

check() {
	if [[ $2 == "$3" ]]; then echo "  ok     $1"; else echo "  FAILED $1: expected '$3', got '$2'"; failed=1; fi
}

# A signed app that only holds its version, packed like a release.
pack() {
	local app=$box/pack/Orbit/Orbit.app
	rm -rf "$box/pack" "$box/orbit.zip"
	mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
	cp /usr/bin/true "$app/Contents/MacOS/Orbit"
	echo "$1" > "$app/Contents/Resources/version"
	plutil -create xml1 "$app/Contents/Info.plist"
	plutil -insert CFBundleExecutable -string Orbit "$app/Contents/Info.plist"
	plutil -insert CFBundleIdentifier -string orbit.test "$app/Contents/Info.plist"
	codesign -s - --force "$app" 2>/dev/null
	if [[ ${2:-} == tampered ]]; then echo changed > "$app/Contents/Resources/version"; fi
	(cd "$box/pack" && zip -qry "$box/orbit.zip" Orbit)
	release "$1" "sha256:$(shasum -a 256 "$box/orbit.zip" | cut -d' ' -f1)"
}

release() {
	echo "[{\"tag_name\": \"v$1\", \"assets\": [{\"browser_download_url\": \"https://example.test/orbit.zip\", \"digest\": \"$2\"}]}]" > "$box/release.json"
}

# Commands that would reach outside the box.
mkdir "$box/bin"
cat > "$box/bin/curl" <<'C'
#!/bin/bash
[[ -e $box/offline ]] && exit 6
while [[ $# -gt 0 ]]; do case $1 in -o) out=$2; shift ;; https://*) url=$1 ;; esac; shift; done
if [[ $url == *.zip ]]; then cp "$box/orbit.zip" "$out"; else cp "$box/release.json" "$out"; fi
C
printf '#!/bin/bash\necho "$1" >> "$box/opened"\n' > "$box/bin/open"
printf '#!/bin/bash\n[[ -e $box/running ]]\n' > "$box/bin/pgrep"
printf '#!/bin/bash\n[[ -e $box/intel ]] || echo 1\n' > "$box/bin/sysctl"
printf '#!/bin/bash\n[[ -e $box/stuck && $1 == */new/* ]] && exit 1\n[[ -e $box/stuck_twice && $1 == */.orbit.* ]] && exit 1\n/bin/mv "$@"\n' > "$box/bin/mv"
chmod +x "$box/bin/"*

# Runs it the way people do, through a pipe. Prints the last line it said.
install() { cat "$here/install.sh" | PATH="$box/bin:$PATH" bash -s -- "$box/My Apps" 2>&1 | tail -1; }
installed() { cat "$box/My Apps/Orbit.app/Contents/Resources/version" 2>/dev/null || echo none; }

echo "first install"
pack 1.0
install >/dev/null
check "the app is there" "$(installed)" 1.0
check "it is opened" "$(cat "$box/opened")" "$box/My Apps/Orbit.app"

echo "update"
pack 2.0
touch "$box/My Apps/Orbit.app/Contents/left over"
install >/dev/null
check "the new version replaces the old one" "$(installed)" 2.0
check "nothing of the old one stays" "$(ls "$box/My Apps/Orbit.app/Contents" | grep -c left)" 0

echo "anything wrong leaves the installed version alone"
pack 3.0
release 3.0 "sha256:$(printf '0%.0s' {1..64})"
check "damaged download" "$(install)" "Orbit was not installed: the download is damaged. Try again."
release 3.0 ""
check "release without a SHA-256" "$(install)" "Orbit was not installed: the newest release has no SHA-256."
echo '[{"tag_name": "v3.0", "assets": []}]' > "$box/release.json"
check "release without a download" "$(install)" "Orbit was not installed: the newest release has no download."
pack 3.0 tampered
check "app changed after it was signed" "$(install)" "Orbit was not installed: the app in the download is damaged."
pack 3.0
for state in offline running intel stuck; do
	touch "$box/$state"
	case $state in
		offline) says="GitHub did not answer. Try again in a few minutes." ;;
		running) says="it is running. Quit it first, then try again." ;;
		intel) says="it needs a Mac with Apple Silicon." ;;
		stuck) says="the app could not be moved to $box/My Apps." ;;
	esac
	check "$state" "$(install)" "Orbit was not installed: $says"
	check "$state: still the old version" "$(installed)" 2.0
	rm "$box/$state"
done
chmod a-w "$box/My Apps"
check "folder that may not be changed" "$(install)" "Orbit was not installed: $box/My Apps cannot be written to."
chmod u+w "$box/My Apps"
check "still the old version" "$(installed)" 2.0
check "script cut off on the way" "$(head -c 2600 "$here/install.sh" | PATH="$box/bin:$PATH" bash -s -- "$box/My Apps" >/dev/null 2>&1; installed)" 2.0
check "no hidden folder stays behind" "$(ls -A "$box/My Apps")" Orbit.app
plutil -replace CFBundleIdentifier -string someone.else "$box/My Apps/Orbit.app/Contents/Info.plist"
check "another app with the same name" "$(install)" "Orbit was not installed: $box/My Apps has another app called Orbit."
plutil -replace CFBundleIdentifier -string orbit.test "$box/My Apps/Orbit.app/Contents/Info.plist"
touch "$box/stuck_twice"
install >/dev/null
check "the old version is kept when it cannot be put back" "$(cat "$box/My Apps/".orbit.*/old.app/Contents/Resources/version)" 2.0
check "opened only after the two installs" "$(wc -l < "$box/opened" | tr -d ' ')" 2

exit $failed
