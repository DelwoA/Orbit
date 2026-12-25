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

RELEASES=${ORBIT_RELEASES:-"https://api.github.com/repos/DelwoA/Orbit/releases?per_page=100"}    # not /latest, which leaves out test versions. release.sh rehearses with its own

stop() {
	if [[ -n ${stage:-} ]]; then
		rm -rf "$stage/new" || true                                          # first: on a full disk there is no room for the message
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

	look_up "$work" 0
	[[ -n $version ]] || stop "version ${beyond%% *} does not run on this Mac, and there is no older one."
	[[ -z $beyond ]] || echo "Orbit ${beyond%% *} does not run on this Mac. $version does."
	find_file "Orbit-$version-macOS-arm64.zip" || stop "the newest release has no download."
	[[ $sum == sha256:* ]] || stop "the newest release has no SHA-256."

	echo "Downloading Orbit $version"
	curl -fL --progress-bar "$url" -o "$work/orbit.zip" || stop "the download broke off. Try again."
	matches "$work/orbit.zip" || stop "the download is damaged. Try again."
	ditto -x -k "$work/orbit.zip" "$work/new" || stop "the download could not be unpacked. Is the disk full?"
	local app=$work/new/Orbit/Orbit.app
	codesign --verify --deep --strict "$app" 2>/dev/null || stop "the app in the download is damaged."
	fits_this_chip "$app"

	not_running                                                             # the download takes a while
	replace "$app" "$folder/Orbit.app"
	echo "Orbit $version is in $folder. The first start prepares the graphics and can take a few minutes."
	open "$folder/Orbit.app"
}

# -a: this script can be a child of the game, and pgrep leaves out its own parents.
running() {
	local code=0
	pgrep -ax Orbit >/dev/null || code=$?
	[[ $code != 1 ]]                                                        # 1: none. Anything else is an error, and then it may be running
}

not_running() {
	if running; then stop "it is running. Quit it first, then try again."; fi
}

# A hidden folder in $1 that goes away at the end: on the same disk, so moving the app is one step.
work_in() {
	work=$(mktemp -d "$1/.orbit.XXXXXX") || stop "$1 cannot be written to."    # not local: see the trap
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

# Asks the signed app itself, in case its release has no table.
fits_this_chip() {
	if names_this_chip "$1/Contents/Info.plist" OrbitNotOn; then stop "Orbit $version does not run on this Mac."; fi
}

info() {
	plutil -extract "$2" raw -o - "$1/Contents/Info.plist" 2>/dev/null
}

# Asks GitHub for the last releases and keeps the answer in the folder $1. Sets $version to the newest one after version $2 that runs on this Mac,
# or to nothing. $beyond then has the newest version that does not run here, and why: "0.3.0 chip" or "0.3.0 macos 15.0".
look_up() {
	local tag i list=
	answer=$1/release.json beyond=
	curl -fsSL --connect-timeout 20 --max-time 60 "$RELEASES" -o "$answer" || stop "GitHub did not answer. Try again in a few minutes."
	for ((i = 0; ; i++)); do
		release=$i
		tag=$(field tag_name) || break
		[[ ! ${tag#v} =~ ^[0-9]+(\.[0-9]+)*$ ]] || list+="${tag#v} $i"$'\n'
	done
	[[ -n $list ]] || stop "the newest release has no version number."
	while read -r version release; do
		if [[ -z $version ]] || at_least "$2" "$version"; then break; fi
		if grep -qxF "$version" "$1/refused" 2>/dev/null; then continue; fi
		if runs_here "$1"; then return; fi
		beyond=${beyond:-$version $reason}
	done < <(sort -rV <<< "$list")
	version=
}

# False when the release says in its table that it is not for this Mac. Then $reason is why. A release without a table runs everywhere.
runs_here() {
	local table=$1/table.json least
	unpacked=
	find_file "Orbit-$version-macOS-arm64.json" || return 0
	curl -fsSL --connect-timeout 20 --max-time 60 "$url" -o "$table" || stop "GitHub did not answer. Try again in a few minutes."
	matches "$table" || stop "the description of version $version is damaged. Try again."
	if names_this_chip "$table" not_on; then reason=chip; return 1; fi
	least=$(plutil -extract macos raw -o - "$table") || least=0
	at_least "$(sw_vers -productVersion)" "$least" || { reason="macos $least"; return 1; }
	unpacked=$(plutil -extract unpacked raw -o - "$table" 2>/dev/null) || unpacked=
	is_number "$unpacked" || unpacked=
}

# True when the list $2 in the file $1 has the chip of this Mac: M1 stands for M1 Pro as well, but not for M10.
names_this_chip() {
	local chip model i=0
	chip=$(sysctl -n machdep.cpu.brand_string) || chip=
	while model=$(plutil -extract "$2.$i" raw -o - "$1" 2>/dev/null); do
		if [[ $chip == "$model" || $chip == "$model "* ]]; then return 0; fi
		i=$((i + 1))
	done
	return 1
}

# Asked of everything that comes from a release before it is counted with, because bash runs commands that it finds inside a number.
is_number() {
	[[ $1 =~ ^(0|[1-9][0-9]*)$ ]]                                           # "08" would be a mistake in octal
}

# Finds the file $1 in the release with the number $release. Sets $file, $url, $size and $sum.
find_file() {
	local i=0
	while file=$(field "assets.$i.name"); do
		if [[ $file == "$1" ]]; then
			url=$(field "assets.$i.browser_download_url") && size=$(field "assets.$i.size") && is_number "$size" && sum=$(field "assets.$i.digest")
			return
		fi
		i=$((i + 1))
	done
	return 1
}

field() {
	plutil -extract "$release.$1" raw -o - "$answer" 2>/dev/null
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
	app=$1 stage=$2 only=
	mkdir -p "$stage"
	exec >"$stage/log.txt" 2>&1
	rm -f "$stage/reopen"
	trap 'kill $(jobs -p) 2>/dev/null || true' EXIT
	[[ -w $(dirname "$app") && -w $app ]] || stop "this copy cannot be changed. Put Orbit in your Applications folder, or get the new version from github.com/DelwoA/Orbit/releases."
	choose
	enough_room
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
	fits_this_chip "$new"
	local least
	least=$(info "$new" LSMinimumSystemVersion) || least=0
	at_least "$(sw_vers -productVersion)" "$least" || stop "Orbit $version needs macOS $least."

	if info "$new" OrbitNotOn >/dev/null; then only=" restart"; fi           # it tells when it is up, so somebody has to be there to see it
	trap '' INT HUP TERM                                                    # shutting down ends the game first, and then there is time for the swap
	wait_for_quit
	asked_for_restart
	step ready same_maker "$new" || stop "the new version was changed while it waited. Try again."    # that can be days
	work_in "$(dirname "$app")"
	step ready mv "$new" "$work/new.app" || stop "the new version could not be moved to $(dirname "$app"). Is the disk full?"
	wait_for_quit                                                           # to another disk the move takes a while, and the game may have been started again
	asked_for_restart
	[[ $(info "$app" CFBundleShortVersionString) == "$have" ]] || stop "Orbit was moved or replaced in the meantime."
	replace "$work/new.app" "$app"
	tidy
	if [[ -n $only ]]; then watch_start; fi
	say "newest $version"
	reopen
}

# A version that tells when it is up is only put in place with somebody there to see it. Otherwise it is offered again the next time.
asked_for_restart() {
	[[ -n $only && ! -e $stage/reopen ]] || return 0
	rm -rf "$stage/new"
	say "found $version $(here) $size"
	exit
}

# The versions made with Unreal write their version into the file "started" when they are up. When this one ends before that, the old version comes
# back: until then it is in $work.
watch_start() {
	local seconds=0
	rm -f "$stage/started"
	open "$app" || seconds=60
	until running || [[ $seconds -ge 60 ]]; do sleep 1; seconds=$((seconds + 1)); done
	while running && ! is_up; do sleep 1; done
	if is_up; then rm -f "$stage/reopen"; return; fi
	echo "$version" >> "$stage/refused" || true                             # not offered again until the player asks for it. A full disk must not end this here
	if ! { mv "$app" "$work/new.app" && mv "$work/old.app" "$app"; }; then
		trap - EXIT                                                         # the only copy that works is in $work, which would be deleted at the end
		open -R "$work/old.app" || true                                     # shows it in the Finder: there is no game now that could say where it is
		stop "Orbit $version did not start on this Mac. The old version is in $work/old.app."
	fi
	stop "Orbit $version did not start on this Mac, so the old version is back."
}

is_up() {
	[[ $(cat "$stage/started" 2>/dev/null) == "$version" ]]
}

# Before the download, because a version made with Unreal takes several gigabytes: the rest of the zip, the new app, and some room for everybody else.
enough_room() {
	local place free needed
	[[ -n $unpacked ]] || unpacked=$(($(du -sm "$app" | cut -f1) * 1000000))
	needed=$(((size - $(here) + unpacked) / 1000000 + 500))
	for place in "$stage" "$(dirname "$app")"; do
		free=$(df -m "$place" | awk 'NR == 2 { print $4 }')                 # not -P: with it the answer is in blocks of 512 bytes
		[[ $free -ge $needed ]] || stop "the disk is too full: $((needed / 1000 + 1)) GB have to be free."
	done
}

# After Restart it should take a moment. Longer means that another Orbit is open, perhaps in the session of another user.
wait_for_quit() {
	local seconds=0
	while running; do
		say "ready $version $size $size$only"
		sleep 1
		if [[ -e $stage/reopen ]]; then seconds=$((seconds + 1)); fi
		[[ $seconds -lt 30 ]] || stop "another Orbit is still open. Quit it, then try again."
	done
}

# True when version $1 is $2 or later.
at_least() {
	[[ $(printf '%s\n' "$1" "$2" | sort -V | tail -1) == "$1" ]]
}

# Which version and which file: the small one with only the changes when there is one for the installed version, or else everything.
# Ends the script when the installed version, $have, is the newest.
choose() {
	local small
	have=$(info "$app" CFBundleShortVersionString) || stop "Orbit is no longer in $(dirname "$app")."
	look_up "$stage" "$have"
	if [[ -z $version ]]; then
		tidy
		say "newest $have${beyond:+ $beyond}"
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
		case $code in
			23) rm -f "$zip"; stop "the disk is full." ;;
			33) rm -f "$zip" ;;                                                # this network cannot go on in the middle of a file
		esac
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
	local old=$app/Contents/Resources/Orbit.pck new=$1/new.bin to=$1/Orbit.app/Contents/Resources from start length
	[[ $(cd "$to" && pwd -P) == "$(cd "$stage" && pwd -P)"/new/* ]] || return 1    # nobody has checked the signature yet, and a link could lead anywhere
	rm -f "$to/Orbit.pck"
	while read -r from start length; do
		[[ $from == old || $from == new ]] || return 1
		{ dd bs=1 skip="$start" count=0 2>/dev/null && head -c "$length"; } < "${!from}" || return 1    # dd only jumps to the start. tail is slow
	done < "$1/pieces.txt" > "$to/Orbit.pck"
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

# In one step, so the game never reads half a line. A disk that is full must not stop the update: the swap needs no room.
say() {
	{ echo "$1" > "$stage/status.new" && mv -f "$stage/status.new" "$stage/status"; } 2>/dev/null || true
}

# The game leaves the file "reopen" when the player chooses Restart, and deletes it when it starts.
reopen() {
	if [[ -e $stage/reopen ]]; then open "$app"; fi
}

tidy() {
	rm -rf "$stage/new" "$stage/unfit" "$stage/table.json" "$stage"/Orbit-*.zip || true    # what cannot be deleted is no reason to end an update half way
}

main "$@"
