#!/bin/bash
# Installs the newest Orbit, or updates it, and opens it:
#
#   curl -fsSL https://raw.githubusercontent.com/DelwoA/Orbit/main/install.sh | bash
#
# It compares the download with the SHA-256 that GitHub publishes for it, and replaces an installed version only when that and the app's
# signature are right.
# To install somewhere other than Applications, add the folder: ... | bash -s -- ~/Games
#
# release.sh also puts this file inside the app, and the game (updates.gd) runs it to update itself:
#
#   install.sh --check  <Orbit.app> <folder>     is there a newer version?
#   install.sh --update <Orbit.app> <folder>     fetch it, wait until the game has quit, and put it in place
#
# It tells the game how far it is in the file "status" in that folder: a word, the version, the bytes that are here and the bytes in all.
# Installed copies keep the script they came with, so the names of the files on the releases page and what is in them must not change.

set -euo pipefail

RELEASES=${ORBIT_RELEASES:-"https://api.github.com/repos/DelwoA/Orbit/releases?per_page=1"}    # not /latest, which leaves out test versions. release.sh rehearses with its own

stop() {
	if [[ -n ${stage:-} ]]; then
		say "failed $1"
		reopen
	fi
	echo "Orbit was not installed: $1" >&2
	exit 1
}

# Everything runs from here, so a script that arrives only in part does nothing.
main() {
	case ${1:-} in
		--check) check "$2" "$3" ;;
		--update) update "$2" "$3" ;;
		*) install "$@" ;;
	esac
}

install() {
	[[ $(sysctl -n hw.optional.arm64 2>/dev/null) == 1 ]] || stop "it needs a Mac with Apple Silicon."    # uname says Intel under Rosetta
	[[ $(sw_vers -productVersion | cut -d. -f1) -ge 14 ]] || stop "it needs macOS 14 or later."
	not_running

	local folder=${1:-/Applications}
	if [[ $# -eq 0 && ! -w $folder ]]; then folder=$HOME/Applications; fi    # an account that may not change Applications
	mkdir -p "$folder" 2>/dev/null && [[ -w $folder ]] || stop "$folder cannot be written to."
	work_in "$folder"

	look_up "$work"
	find_file "Orbit-$version-macOS-arm64.zip" || stop "the newest release has no download."
	[[ $sum == sha256:* ]] || stop "the newest release has no SHA-256."

	echo "Downloading Orbit $version"
	curl -fL --progress-bar "$url" -o "$work/orbit.zip" || stop "the download broke off. Try again."
	matches "$work/orbit.zip" || stop "the download is damaged. Try again."
	ditto -x -k "$work/orbit.zip" "$work/new" || stop "the download could not be unpacked. Is the disk full?"
	local app=$work/new/Orbit/Orbit.app
	codesign --verify --deep --strict "$app" 2>/dev/null || stop "the app in the download is damaged."

	not_running                                                             # the download takes a while
	replace "$app" "$folder/Orbit.app"
	echo "Orbit $version is in $folder. The first start prepares the graphics and can take a few minutes."
	open "$folder/Orbit.app"
}

# -a: this script can be a child of the game, and pgrep leaves out its own parents.
running() {
	pgrep -ax Orbit >/dev/null
}

not_running() {
	if running; then stop "it is running. Quit it first, then try again."; fi
}

# A hidden folder in $1 that goes away at the end: on the same disk, so moving the app is one step.
work_in() {
	work=$(mktemp -d "$1/.orbit.XXXXXX")                                    # not local: see the trap
	trap 'rm -rf "$work"' EXIT
}

# Puts the app $1 in the place of $2.
replace() {
	trap '' INT HUP TERM                                                    # from here the old version exists only in $work
	if [[ -e $2 ]]; then
		[[ $(info "$2" CFBundleIdentifier) == "$(info "$1" CFBundleIdentifier)" ]] || stop "$(dirname "$2") has another app called Orbit."
		mv "$2" "$work/old.app" || stop "the old version could not be replaced. Move it to the Trash, then try again."
	fi
	if ! mv "$1" "$2"; then
		if [[ -e $work/old.app ]]; then mv "$work/old.app" "$2" || keep_old; fi
		stop "the app could not be moved to $(dirname "$2")."
	fi
}

# The only copy left is in $work, which would be deleted at the end.
keep_old() {
	trap - EXIT
	echo "The old version is in $work/old.app" >&2
}

info() {
	plutil -extract "$2" raw -o - "$1/Contents/Info.plist" 2>/dev/null
}

# Asks GitHub for the newest release and keeps the answer in the folder $1. Sets $version.
look_up() {
	answer=$1/release.json
	curl -fsSL --connect-timeout 20 --max-time 60 "$RELEASES" -o "$answer" || stop "GitHub did not answer. Try again in a few minutes."
	version=$(field tag_name) || stop "the newest release has no version number."
	version=${version#v}
	[[ $version =~ ^[0-9]+(\.[0-9]+)*$ ]] || stop "the newest release has no version number."
}

# Finds the file $1 in that release. Sets $file, $url, $size and $sum.
find_file() {
	local i=0
	while file=$(field "assets.$i.name"); do
		if [[ $file == "$1" ]]; then
			url=$(field "assets.$i.browser_download_url") && size=$(field "assets.$i.size") && sum=$(field "assets.$i.digest")
			return
		fi
		i=$((i + 1))
	done
	return 1
}

field() {
	plutil -extract "0.$1" raw -o - "$answer" 2>/dev/null
}

matches() {
	echo "${sum#sha256:}  $1" | shasum -a 256 -c - >/dev/null 2>&1
}

# ---- what the game uses ----

check() {
	app=$1 stage=$2
	mkdir -p "$stage"
	choose
	say "found $version $(here) $size"
}

update() {
	app=$1 stage=$2
	mkdir -p "$stage"
	exec >"$stage/log.txt" 2>&1
	rm -f "$stage/reopen"
	trap 'kill $(jobs -p) 2>/dev/null || true' EXIT
	[[ -w $(dirname "$app") ]] || stop "Orbit cannot be changed where it is now. Move it to the Applications folder, then open it from there."
	choose
	fetch
	rm -rf "$stage/new"
	step preparing ditto -x -k "$stage/$file" "$stage/new" || stop "the download could not be unpacked. Is the disk full?"
	local new=$stage/new/Orbit/Orbit.app
	if [[ $file == *-from-* ]]; then step preparing join "$stage/new/Orbit" || stop "the new version could not be put together. Is the disk full?"; fi
	if ! step preparing same_maker "$new"; then
		rm -rf "$stage/new" "${stage:?}/$file"
		[[ $file == *-from-* ]] || stop "the new version is not signed by the maker of this one."
		echo "$file" > "$stage/unfit"                                        # this copy was changed. The full download does not depend on it
		choose
		say "found $version $(here) $size"
		return
	fi
	[[ $(info "$new" CFBundleShortVersionString) == "$version" ]] || stop "the release holds another version than it says."

	trap '' INT HUP TERM                                                    # shutting down ends the game first, and then there is time for the swap
	while running; do
		say "ready $version $size $size"
		sleep 1
	done
	[[ $(info "$app" CFBundleShortVersionString) == "$have" ]] || stop "Orbit was moved or replaced in the meantime."
	work_in "$(dirname "$app")"
	mv "$new" "$work/new.app" || stop "the new version could not be moved to $(dirname "$app"). Is the disk full?"
	replace "$work/new.app" "$app"
	tidy
	say "newest $version"
	reopen
}

# Which version and which file: the small one with only the changes when there is one for the installed version, or else everything.
# Ends the script when the installed version, $have, is the newest.
choose() {
	look_up "$stage"
	local small
	have=$(info "$app" CFBundleShortVersionString) || stop "Orbit is no longer in $(dirname "$app")."
	if [[ $(printf '%s\n' "$have" "$version" | sort -V | tail -1) == "$have" ]]; then
		tidy
		say "newest $have"
		exit
	fi
	small=Orbit-$version-from-$have.zip
	if [[ $(cat "$stage/unfit" 2>/dev/null) == "$small" ]] || ! find_file "$small"; then
		find_file "Orbit-$version-macOS-arm64.zip" || stop "the newest release has no download."
	fi
	[[ $sum == sha256:* ]] || stop "the newest release has no SHA-256."
	find "$stage" -name 'Orbit-*.zip' ! -name "$file" -delete               # parts of a version that is no longer the newest
}

# Downloads $file, or the rest of it.
fetch() {
	local zip=$stage/$file code=0 try
	if [[ $(here) -ge $size ]] && ! step preparing matches "$zip"; then rm -f "$zip"; fi
	[[ $(here) -lt $size ]] || return 0
	for try in 1 2 3; do
		if [[ $try != 1 ]]; then step downloading sleep 5; fi
		code=0
		step downloading curl -fsSL -C - --connect-timeout 20 --speed-limit 1000 --speed-time 60 "$url" -o "$zip" || code=$?
		[[ $code != 23 ]] || stop "the disk is full."
		[[ $code != 0 ]] || break
	done
	[[ $code == 0 ]] || stop "the download broke off. Try again to carry on from there."
	step preparing matches "$zip" || { rm -f "$zip"; stop "the download is damaged. Try again."; }
}

# Runs a slow command, and tells the game every second that it is still at work.
step() {
	local word=$1 job
	shift
	"$@" &
	job=$!
	while kill -0 "$job" 2>/dev/null; do
		say "$word $version $(here) $size"
		sleep 1
	done
	wait "$job"
}

# Puts the game file together: pieces.txt says which bytes come from the installed one and which from new.bin.
join() {
	local old=$app/Contents/Resources/Orbit.pck new=$1/new.bin from start length
	while read -r from start length; do
		[[ $from == old || $from == new ]] || return 1
		{ dd bs=1 skip="$start" count=0 2>/dev/null && head -c "$length"; } < "${!from}" || return 1    # dd only jumps to the start. tail is slow
	done < "$1/pieces.txt" > "$1/Orbit.app/Contents/Resources/Orbit.pck"
}

# True when the app $1 is whole and meets the rule macOS keeps for the installed one: the same name, signed by the same developer.
same_maker() {
	local rule
	rule=$(codesign -d -r- "$app" 2>/dev/null) || return 1
	codesign --verify --deep --strict -R "=${rule#*designated => }" "$1"
}

here() {
	stat -f %z "$stage/$file" 2>/dev/null || echo 0
}

say() {
	echo "$1" > "$stage/status.new"
	mv -f "$stage/status.new" "$stage/status"                               # in one step, so the game never reads half a line
}

reopen() {
	if [[ -e $stage/reopen ]]; then
		rm -f "$stage/reopen"
		open "$app"
	fi
}

tidy() {
	rm -rf "$stage/new" "$stage/unfit" "$stage"/Orbit-*.zip
}

main "$@"
