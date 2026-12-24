#!/bin/bash
# Installs the newest Orbit, or updates it, and opens it:
#
#   curl -fsSL https://raw.githubusercontent.com/DelwoA/Orbit/main/install.sh | bash
#
# Browsers mark what they download, and macOS blocks marked apps that Apple has not notarised. curl leaves no mark, so the app opens like
# any other. In place of Apple's check, this compares the download with the SHA-256 that GitHub publishes for it.
# To install somewhere other than Applications, add the folder: ... | bash -s -- ~/Games

set -euo pipefail

RELEASES="https://api.github.com/repos/DelwoA/Orbit/releases?per_page=1"   # not /latest, which leaves out test versions

stop() {
	echo "Orbit was not installed: $1" >&2
	exit 1
}

# Everything runs from here, so a script that arrives only in part does nothing.
main() {
	[[ $(uname -s) == Darwin && $(uname -m) == arm64 ]] || stop "it needs a Mac with Apple Silicon."
	[[ $(sw_vers -productVersion | cut -d. -f1) -ge 14 ]] || stop "it needs macOS 14 or later."
	if pgrep -x Orbit >/dev/null; then stop "it is running. Quit it first, then try again."; fi

	local folder=${1:-/Applications}
	if [[ $# -eq 0 && ! -w $folder ]]; then folder=$HOME/Applications; fi    # an account that may not change Applications
	mkdir -p "$folder" 2>/dev/null && [[ -w $folder ]] || stop "$folder cannot be written to."

	work=$(mktemp -d)                                                       # not local: the trap runs after main has ended
	trap 'rm -rf "$work"' EXIT

	curl -fsSL "$RELEASES" -o "$work/release.json" || stop "GitHub did not answer. Try again in a few minutes."
	local version url sum
	version=$(field tag_name) && url=$(field assets.0.browser_download_url) && sum=$(field assets.0.digest) || stop "the newest release has no download."
	[[ $sum == sha256:* ]] || stop "the newest release has no SHA-256."

	echo "Downloading Orbit ${version#v}"
	curl -fL --progress-bar "$url" -o "$work/orbit.zip" || stop "the download broke off. Try again."
	echo "${sum#sha256:}  $work/orbit.zip" | shasum -a 256 -c - >/dev/null 2>&1 || stop "the download is damaged. Try again."
	ditto -x -k "$work/orbit.zip" "$work/new" || stop "the download could not be unpacked. Is the disk full?"
	local app=$work/new/Orbit/Orbit.app
	codesign --verify --deep --strict "$app" 2>/dev/null || stop "the app in the download is damaged."

	if [[ -e $folder/Orbit.app ]]; then mv "$folder/Orbit.app" "$work/old.app" || stop "the old version could not be replaced."; fi
	if ! mv "$app" "$folder/Orbit.app"; then
		rm -rf "$folder/Orbit.app"
		if [[ -e $work/old.app ]]; then mv "$work/old.app" "$folder/Orbit.app"; fi
		stop "the app could not be moved to $folder."
	fi
	echo "Orbit ${version#v} is in $folder. The first start prepares the graphics and can take a few minutes."
	open "$folder/Orbit.app"
}

field() {
	plutil -extract "0.$1" raw -o - "$work/release.json" 2>/dev/null
}

main "$@"
