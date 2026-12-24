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
	[[ $(sysctl -n hw.optional.arm64 2>/dev/null) == 1 ]] || stop "it needs a Mac with Apple Silicon."    # uname says Intel under Rosetta
	[[ $(sw_vers -productVersion | cut -d. -f1) -ge 14 ]] || stop "it needs macOS 14 or later."
	not_running

	local folder=${1:-/Applications}
	if [[ $# -eq 0 && ! -w $folder ]]; then folder=$HOME/Applications; fi    # an account that may not change Applications
	mkdir -p "$folder" 2>/dev/null && [[ -w $folder ]] || stop "$folder cannot be written to."

	work=$(mktemp -d "$folder/.orbit.XXXXXX")                               # on the same disk, so moving the app is one step. Not local: see the trap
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

	not_running                                                             # the download takes a while
	trap '' INT HUP TERM                                                    # from here the old version exists only in $work
	if [[ -e $folder/Orbit.app ]]; then
		[[ $(identifier "$folder/Orbit.app") == "$(identifier "$app")" ]] || stop "$folder has another app called Orbit."
		mv "$folder/Orbit.app" "$work/old.app" || stop "the old version could not be replaced. Move it to the Trash, then try again."
	fi
	if ! mv "$app" "$folder/Orbit.app"; then
		if [[ -e $work/old.app ]]; then mv "$work/old.app" "$folder/Orbit.app" || keep_old; fi
		stop "the app could not be moved to $folder."
	fi
	echo "Orbit ${version#v} is in $folder. The first start prepares the graphics and can take a few minutes."
	open "$folder/Orbit.app"
}

not_running() {
	if pgrep -x Orbit >/dev/null; then stop "it is running. Quit it first, then try again."; fi
}

# The only copy left is in $work, which would be deleted at the end.
keep_old() {
	trap - EXIT
	echo "The old version is in $work/old.app" >&2
}

identifier() {
	plutil -extract CFBundleIdentifier raw -o - "$1/Contents/Info.plist" 2>/dev/null
}

field() {
	plutil -extract "0.$1" raw -o - "$work/release.json" 2>/dev/null
}

main "$@"
