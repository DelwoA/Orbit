#!/bin/bash
# Tests install.sh with a small stand-in for the app. Nothing is downloaded and nothing outside a temporary folder changes.
#   bash tests/install.sh

set -uo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
box=$(mktemp -d)
trap 'chflags -R nouchg "$box"; chmod -R u+w "$box"; rm -rf "$box"' EXIT
export box
failed=0

check() {
	if [[ $2 == "$3" ]]; then echo "  ok     $1"; else echo "  FAILED $1: expected '$3', got '$2'"; failed=1; fi
}

# A signed app that only holds its version and a small game file, packed like a release.
pack() {
	local app=$box/pack/Orbit/Orbit.app
	rm -rf "$box/pack" "$box/web"
	mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources" "$box/web"
	cp /usr/bin/true "$app/Contents/MacOS/Orbit"
	echo "$1" > "$app/Contents/Resources/version"
	game_file "$1" "$app/Contents/Resources/Orbit.pck"
	plutil -create xml1 "$app/Contents/Info.plist"
	plutil -insert CFBundleExecutable -string Orbit "$app/Contents/Info.plist"
	plutil -insert CFBundleIdentifier -string "${signer:-orbit.test}" "$app/Contents/Info.plist"
	plutil -insert CFBundleShortVersionString -string "${inside:-$1}" "$app/Contents/Info.plist"
	plutil -insert LSMinimumSystemVersion -string "${needs:-14.0}" "$app/Contents/Info.plist"
	if [[ -n ${unreal:-} ]]; then plutil -insert OrbitNotOn -json '["Apple M1"]' "$app/Contents/Info.plist"; fi    # tells when it is up
	codesign -s - --force -r="designated => identifier \"${signer:-orbit.test}\"" "$app" 2>/dev/null
	if [[ ${2:-} == tampered ]]; then echo changed > "$app/Contents/Resources/version"; fi
	(cd "$box/pack" && zip -qry "$box/web/Orbit-$1-macOS-arm64.zip" Orbit)
	release "$1"
}

# Adds the table that says what version $1 needs: the chips it does not run on, the oldest macOS and the bytes it takes.
table() {
	echo "{\"version\": \"$1\", \"macos\": \"$3\", \"not_on\": [$2], \"unpacked\": ${4:-5000}, \"files\": []}" > "$box/web/Orbit-$1-macOS-arm64.json"
	release "$1"
}

# What GitHub would answer for the files in $box/web. The full download comes last, so nothing may count on its place.
release() {
	local file list=
	for file in $(ls -r "$box/web"); do
		list+=", {\"name\": \"$file\", \"size\": ${size_says:-$(stat -f %z "$box/web/$file")}, \"browser_download_url\": \"https://example.test/$file\", \"digest\": \"${2-sha256:$(shasum -a 256 "$box/web/$file" | cut -d' ' -f1)}\"}"
	done
	echo "[{\"tag_name\": \"v$1\", \"assets\": [${list#, }]}]" > "$box/release.json"
}

# A file in the format of Godot's game file (version 4): three parts that never change and one that holds the version.
game_file() {
	python3 -I - "$1" "$2" <<'P'
import hashlib, struct, sys
parts = {"a.bin": b"a" * 5000, "version": sys.argv[1].encode() * 40, "b.bin": bytes(range(256)) * 90, "c.bin": b"c" * 77}
body, index = b"", struct.pack("<I", len(parts))
for name, data in parts.items():
    index += struct.pack("<I", len(name)) + name.encode() + struct.pack("<2Q", len(body), len(data)) + hashlib.md5(data).digest() + bytes(4)
    body += data + bytes(-len(data) % 32)
open(sys.argv[2], "wb").write(b"GDPC" + struct.pack("<5I2Q", 4, 4, 8, 0, 2, 112, 112 + len(body)) + bytes(72) + body + index)
P
}

# Adds the file with only the changes since the version that is installed, made the way release.sh makes it.
pack_small() {
	local from to=$box/pack/Orbit/Orbit.app name
	from=$(installed)
	name=Orbit-$1-from-$from
	rm -rf "$box/small"
	mkdir -p "$box/small/Orbit"
	cp -R "$to" "$box/small/Orbit/"
	rm "$box/small/Orbit/Orbit.app/Contents/Resources/Orbit.pck"
	python3 -I "$here/pipeline/small_update.py" "$box/My Apps/Orbit.app/Contents/Resources/Orbit.pck" "$to/Contents/Resources/Orbit.pck" "$box/small/Orbit"
	(cd "$box/small" && zip -qry "$box/web/$name.zip" Orbit)
	release "$1"
}

# Commands that would reach outside the box.
mkdir "$box/bin"
cat > "$box/bin/curl" <<'C'
#!/bin/bash
[[ -e $box/offline ]] && exit 6
on=
while [[ $# -gt 0 ]]; do case $1 in -o) out=$2; shift ;; -C) on=1; shift ;; https://*) url=$1 ;; esac; shift; done
if [[ $url == *.json ]]; then cp "$box/web/${url##*/}" "$out"; exit; fi
if [[ $url != *.zip ]]; then cp "$box/release.json" "$out"; exit; fi
have=0
if [[ $on && -e $out ]]; then have=$(stat -f %z "$out"); else : > "$out"; fi
[[ -e $box/no_ranges && $have != 0 ]] && exit 33
[[ -e $box/full_disk ]] && { echo part >> "$out"; exit 23; }
echo "${url##*/} from $have" >> "$box/fetched"
if [[ -e $box/breaks_off ]]; then tail -c +$((have + 1)) "$box/web/${url##*/}" | head -c 100 >> "$out"; exit 18; fi
tail -c +$((have + 1)) "$box/web/${url##*/}" >> "$out"
C
printf '#!/bin/bash\n/bin/sleep 0.05\n' > "$box/bin/sleep"
cat > "$box/bin/open" <<'O'
#!/bin/bash
echo "$*" >> "$box/opened"
does=$(cat "$box/start_does" 2>/dev/null)
rm -f "$box/start_does"
[[ $does != refuse ]] || exit 1
[[ -n $does ]] || exit 0
touch "$box/running"
if [[ $does == up ]]; then
	(/bin/sleep 0.3; plutil -extract CFBundleShortVersionString raw "$1/Contents/Info.plist" | tr -d '\n' > "$box/player data/update/started") &
else
	(/bin/sleep 0.3; rm "$box/running") &
fi
O
printf '#!/bin/bash\n[[ -e $box/small_disk ]] || exec /bin/df "$@"\nfree=700; [[ $1 != *P* ]] || free=$((free * 2048))\nprintf "Filesystem 1M-blocks Used Available Capacity Mounted on\\n/dev/disk1 9000 8300 $free 92%%%% /\\n"\n' > "$box/bin/df"
printf '#!/bin/bash\n[[ -e $box/pgrep_fails ]] && exit 3\n[[ -e $box/running && $1 == -a* ]]\n' > "$box/bin/pgrep"                  # without -a the real one leaves out the parents of this script, so the game
printf '#!/bin/bash\n[[ $* != *brand* ]] || { cat "$box/chip" 2>/dev/null || echo "Apple M2"; exit; }\n[[ -e $box/intel ]] || echo 1\n' > "$box/bin/sysctl"
printf '#!/bin/bash\n[[ -e $box/stuck && $1 == *new* && $2 == */Orbit.app ]] && exit 1\n[[ -e $box/stuck_twice && $1 == */.orbit.* && $2 == */Orbit.app ]] && exit 1\n[[ -e $box/stuck_back && $1 == */.orbit.*/* && $1 != */new.app && $2 == */Orbit.app ]] && exit 1\n[[ -e $box/started_again && $2 == */new.app ]] && touch "$box/running"\n[[ -e $box/slow_disk && $2 == */new.app ]] && /bin/sleep 3\n/bin/mv "$@"\n' > "$box/bin/mv"
printf '#!/bin/bash\n[[ -e $box/no_room ]] && exit 1\n/usr/bin/head "$@"\n' > "$box/bin/head"
printf '#!/bin/bash\n[[ -e $box/no_folder ]] && exit 1\n/usr/bin/mktemp "$@"\n' > "$box/bin/mktemp"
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
check "and the Finder shows it" "$(grep -e "^-R" "$box/opened")" "-R $(ls -d "$box/My Apps/".orbit.*)/old.app"
check "opened only after the two installs" "$(grep -vc -e "^-R" "$box/opened")" 2
rm "$box/stuck_twice"

# From here on the way the game does it: it starts the script inside the app, and reads what that writes into a file.
script=$here/install.sh
stage="$box/player data/update"
app="$box/My Apps/Orbit.app"
status() { cat "$stage/status" 2>/dev/null; }
look() { PATH="$box/bin:$PATH" bash "$script" --check "$app" "$stage"; }
update() { PATH="$box/bin:$PATH" bash "$script" --update "$app" "$stage"; }
until_says() { local i; for i in {1..200}; do [[ $(status) == $1* ]] && return; /bin/sleep 0.05; done; echo "  (still: $(status))"; }
fresh() {                                                           # version 1.0 is installed and nothing has been downloaded
	rm -rf "$box/My Apps" "$stage" "$box/fetched" "$box/opened"
	pack 1.0
	mkdir -p "$box/My Apps"
	cp -R "$box/pack/Orbit/Orbit.app" "$app"
}

echo "the game looks for a new version"
fresh
look
check "the same version" "$(status)" "newest 1.0"
pack 0.9
look
check "an older one is not offered" "$(status)" "newest 1.0"
pack 1.0.10
look
check "a newer one, with its size" "$(status)" "found 1.0.10 0 $(stat -f %z "$box/web/Orbit-1.0.10-macOS-arm64.zip")"
plutil -replace CFBundleShortVersionString -string 1.0.9 "$app/Contents/Info.plist"
look
check "1.0.10 is newer than 1.0.9" "$(status | cut -d' ' -f1,2)" "found 1.0.10"
pack 2.0
pack_small 2.0
look
check "the small file when there is one for this version" "$(status | cut -d' ' -f1,2)" "found 2.0"
fresh
pack 2.0
pack_small 2.0
look
check "its size is the one that is shown" "$(status)" "found 2.0 0 $(stat -f %z "$box/web/Orbit-2.0-from-1.0.zip")"
sed -i '' 's/v2.0/v2.0; rm -rf/' "$box/release.json"
look
check "a version that is not a number is no version" "$(status)" "failed the newest release has no version number."
touch "$box/offline"
look 2>/dev/null
check "no internet" "$(status)" "failed GitHub did not answer. Try again in a few minutes."
rm "$box/offline"

echo "versions that are not for every Mac"
fresh
pack 2.0
table 2.0 '"Apple M1"' 14.0
for chip in "Apple M1" "Apple M1 Pro" "Apple M1 Ultra"; do
	echo "$chip" > "$box/chip"
	look
	check "$chip" "$(status)" "newest 1.0 2.0 chip"
done
update
check "and it is not downloaded either" "$(status) $(cat "$box/fetched" 2>/dev/null)" "newest 1.0 2.0 chip "
for chip in "Apple M2" "Apple M10" "Apple M3 Max"; do
	echo "$chip" > "$box/chip"
	look
	check "$chip" "$(status | cut -d' ' -f1,2)" "found 2.0"
done
table 2.0 '"Apple M1"' 99.0
look
check "an older macOS, known before the download" "$(status)" "newest 1.0 2.0 macos 99.0"
echo "{" >> "$box/web/Orbit-2.0-macOS-arm64.json"
look 2>/dev/null
check "a table with another SHA-256" "$(status)" "failed the description of version 2.0 is damaged. Try again."
pack 2.0
table 2.0 '"Apple M1"' 14.0
mv "$box/web" "$box/web2"
mv "$box/release.json" "$box/release2.json"
pack 1.5
mv "$box/web2"/* "$box/web/"
echo "[$(sed 's/^\[//; s/\]$//' "$box/release.json"), $(sed 's/^\[//; s/\]$//' "$box/release2.json")]" > "$box/both.json"    # 1.5 came out after 2.0
cp "$box/both.json" "$box/release.json"
look
check "the newest is the one with the highest number" "$(status | cut -d' ' -f1,2)" "found 2.0"
echo "Apple M1" > "$box/chip"
look
check "a Mac with an M1 still gets what is made for it" "$(status | cut -d' ' -f1,2)" "found 1.5"
update
check "and that works" "$(installed) $(cat "$box/fetched")" "1.5 Orbit-1.5-macOS-arm64.zip from 0"
look
check "after that there is nothing more" "$(status)" "newest 1.5 2.0 chip"
rm -rf "$app"
install >/dev/null
check "a first install takes that one as well" "$(installed)" 1.5
echo "[$(sed 's/^\[//; s/\]$//' "$box/release2.json")]" > "$box/release.json"
check "or says that there is none" "$(install)" "Orbit was not installed: version 2.0 does not run on this Mac, and there is no older one."
rm "$box/chip"

fresh
pack 2.0
table 2.0 "" 14.0 "\"size[\$(touch $box/ran)]\""
update
check "a table cannot run a command" "$(ls "$box/ran" 2>/dev/null) $(installed)" " 2.0"
for size_says in "\"size[\$(touch $box/ran)]\"" "\"08\""; do
	fresh
	pack 2.0
	update 2>/dev/null
	check "nor the size of a file: $size_says" "$(ls "$box/ran" 2>/dev/null) $(installed) $(status)" " 1.0 failed the newest release has no download."
done
unset size_says
fresh
unreal=1 pack 2.0
echo "Apple M1" > "$box/chip"
update 2>/dev/null
check "a release without its table: the app itself says it" "$(installed) $(status)" "1.0 failed Orbit 2.0 does not run on this Mac."
check "at a first install too" "$(install) $(installed)" "Orbit was not installed: Orbit 2.0 does not run on this Mac. 1.0"
rm "$box/chip"

echo "a version that says when it is up"
comes_out() { unreal=1 pack "$1"; table "$1" '"Apple M1"' 14.0; }
restarts() {                                                        # the player gets the new version and chooses Restart, and it then does $1
	touch "$box/running"
	update 2>/dev/null &
	until_says ready
	touch "$stage/reopen"
	echo "$1" > "$box/start_does"
	rm "$box/running"
	wait $!
}
restarted() { fresh; comes_out 2.0; restarts "$1"; }
restarted up
check "it stays when it is up" "$(installed) $(status)" "2.0 newest 2.0"
check "it is opened once" "$(wc -l < "$box/opened" | tr -d ' ')" 1
check "nothing stays behind" "$(ls -A "$box/My Apps") $(ls "$stage" | grep -c -e reopen -e zip -e new)" "Orbit.app 0"
rm "$box/running"
for how in crash refuse; do
	fresh
	mkdir -p "$stage"
	printf 2.0 > "$stage/started"                                   # from an earlier try
	comes_out 2.0
	restarts $how
	check "$how: the old one is back" "$(installed) $(status)" "1.0 failed Orbit 2.0 did not start on this Mac, so the old version is back."
	check "$how: and opened" "$(wc -l < "$box/opened" | tr -d ' ')" 2
	check "$how: nothing stays behind" "$(ls -A "$box/My Apps")" Orbit.app
	look
	check "$how: it is not offered again" "$(status)" "newest 1.0"
done
for what in refused unfit; do
	fresh
	mkdir -p "$stage"
	if [[ $what == refused ]]; then mkdir "$stage/refused"; else touch "$stage/unfit"; chflags uchg "$stage/unfit"; fi    # as on a full disk
	comes_out 2.0
	restarts crash
	check "$what cannot be changed: the old one is back all the same" "$(installed) $(status)" "1.0 failed Orbit 2.0 did not start on this Mac, so the old version is back."
	chflags -R nouchg "$stage"
done
fresh
mkdir -p "$stage"
printf 2.0 > "$stage/started"
chflags uchg "$stage/started"
comes_out 2.0
restarts crash
check "what an earlier try wrote cannot be deleted: nothing changes" "$(installed) $(status)" "1.0 failed $stage cannot be written to."
check "and the game is open again" "$(wc -l < "$box/opened" | tr -d ' ')" 1
chflags nouchg "$stage/started"
restarted crash
pack 2.1
look
check "but the next one is" "$(status | cut -d' ' -f1,2)" "found 2.1"
comes_out 2.1
restarts crash
pack 2.0
look
check "two that did not start: neither is offered" "$(status)" "newest 1.0"
touch "$box/stuck_back"
restarted crash
check "the old one cannot be put back: it is kept" "$(cat "$box/My Apps/".orbit.*/old.app/Contents/Resources/version)" 1.0
check "and the message says where" "$(status)" "failed Orbit 2.0 did not start on this Mac. The old version is in $(ls -d "$box/My Apps/".orbit.*)/old.app."
check "and the Finder shows it" "$(grep -e "^-R" "$box/opened")" "-R $(ls -d "$box/My Apps/".orbit.*)/old.app"
# A full disk cannot take the log either, and then the Finder is all that tells the player.
shown=$(bash -ec "work=here; open() { echo \"\$*\"; }; $(sed -n '/^keep_old() {/,/^}/p' "$here/install.sh"); keep_old" 2>&-)
check "and shows it when the log cannot be written" "$shown" "-R here/old.app"
rm "$box/stuck_back"
fresh
comes_out 2.0
touch "$box/running"
update 2>/dev/null &
until_says ready
touch "$box/started_again" "$stage/reopen"
rm "$box/running"
until [[ -e $box/running ]]; do /bin/sleep 0.05; done
rm "$box/started_again" "$stage/reopen"                             # the game does the second when it starts
rm "$box/running"
wait $!
check "started again during the move and then quit without Restart: nothing changes" "$(installed) $(status | cut -d' ' -f1,2)" "1.0 found 2.0"
fresh
comes_out 2.0
touch "$box/running"
update 2>/dev/null &
until_says ready
check "the game knows that it needs Restart" "$(status | cut -d' ' -f5)" restart
rm "$box/running"
wait $!
check "after quitting nothing changes, because nobody would see whether it starts" "$(installed) $(ls -A "$box/My Apps")" "1.0 Orbit.app"
look
check "it is offered again, already here" "$(status)" "found 2.0 $(stat -f '%z %z' "$box/web/Orbit-2.0-macOS-arm64.zip")"
restarts up
check "and is not fetched twice" "$(installed) $(wc -l < "$box/fetched" | tr -d ' ')" "2.0 1"
rm -f "$box/running" "$box/start_does"

echo "update from inside the game"
for kind in full small; do
	fresh
	pack 2.0
	[[ $kind == full ]] || pack_small 2.0
	touch "$box/running"
	update &
	until_says ready
	check "$kind: nothing changes while the game runs" "$(installed)" 1.0
	rm "$box/running"
	wait $!
	check "$kind: the new version is there after quitting" "$(installed)" 2.0
	check "$kind: exactly the published app" "$(diff -r "$app" "$box/pack/Orbit/Orbit.app" && echo same)" same
	check "$kind: only this file was fetched" "$(cut -d' ' -f1 "$box/fetched")" "$([[ $kind == full ]] && echo Orbit-2.0-macOS-arm64.zip || echo Orbit-2.0-from-1.0.zip)"
	check "$kind: not opened, because the player had quit" "$(cat "$box/opened" 2>/dev/null)" ""
	check "$kind: the download is gone" "$(ls "$stage" | grep -c -e zip -e new)" 0
	check "$kind: no hidden folder stays behind" "$(ls -A "$box/My Apps")" Orbit.app
done
fresh
pack 2.0
touch "$box/running"
update &
until_says ready
touch "$stage/reopen"
rm "$box/running"
wait $!
check "opened again after Restart" "$(cat "$box/opened")" "$app"

echo "a small file that does not fit"
fresh
pack 2.0
pack_small 2.0
printf x | dd of="$app/Contents/Resources/Orbit.pck" bs=1 seek=200 conv=notrunc 2>/dev/null
update
check "the full download is offered, not fetched unasked" "$(status) $(wc -l < "$box/fetched" | tr -d ' ')" "found 2.0 0 $(stat -f %z "$box/web/Orbit-2.0-macOS-arm64.zip") 1"
look
check "still offered at the next start" "$(status | cut -d' ' -f4)" "$(stat -f %z "$box/web/Orbit-2.0-macOS-arm64.zip")"
update
check "and works" "$(installed)" 2.0

echo "a small file with a link that leads out of its folder"
for what in Orbit.pck ""; do
	fresh
	pack 2.0
	pack_small 2.0
	mkdir -p "$box/outside"
	echo mine > "$box/outside/Orbit.pck"
	linked=$box/small/Orbit/Orbit.app/Contents/Resources${what:+/$what}
	rm -rf "$linked"
	ln -s "$box/outside${what:+/$what}" "$linked"
	(cd "$box/small" && rm "$box/web/Orbit-2.0-from-1.0.zip" && zip -qry "$box/web/Orbit-2.0-from-1.0.zip" Orbit)
	release 2.0
	update 2>/dev/null
	check "${what:-the folder}: the file it leads to stays as it was" "$(cat "$box/outside/Orbit.pck")" mine
done

echo "a download that breaks off"
fresh
pack 2.0
touch "$box/breaks_off"
update 2>/dev/null
check "says so" "$(status)" "failed the download broke off. Try again to carry on from there."
rm "$box/breaks_off"
look
check "what is there already counts" "$(status | cut -d' ' -f3)" 300
update
check "goes on where it stopped" "$(tail -1 "$box/fetched")" "Orbit-2.0-macOS-arm64.zip from 300"
check "and works" "$(installed)" 2.0
fresh
pack 2.0
touch "$box/breaks_off"
update 2>/dev/null
rm "$box/breaks_off"
touch "$box/no_ranges"
mkdir -p "$stage/new/Orbit/Orbit.app/Contents"
echo old > "$stage/new/Orbit/Orbit.app/Contents/left over"
update
check "starts from the beginning when the network cannot do that" "$(installed)" 2.0
check "nothing of an update that was killed gets into the app" "$(ls "$app/Contents" | grep -c left)" 0
rm "$box/no_ranges"

echo "anything wrong leaves the installed version alone"
fails() { check "$1" "$(update 2>/dev/null; status)" "failed $2"; check "$1: still the old version" "$(installed)" 1.0; }
fresh
pack 2.0
release 2.0 "sha256:$(printf '0%.0s' {1..64})"
fails "damaged download" "the download is damaged. Try again."
check "the damaged file is not kept" "$(ls "$stage" | grep -c zip)" 0
fresh
signer=someone.else pack 2.0
fails "signed by somebody else" "the new version is not signed by the maker of this one."
fresh
pack 2.0 tampered
fails "changed after it was signed" "the new version is not signed by the maker of this one."
fresh
inside=1.5 pack 2.0
fails "another version inside than announced" "the release holds another version than it says."
fresh
pack 2.0
touch "$box/full_disk"
fails "no room for the download" "the disk is full."
check "what it had downloaded makes room again" "$(ls "$stage" | grep -c zip)" 0
rm "$box/full_disk"
fresh
pack 2.0
table 2.0 "" 14.0 3000000000
touch "$box/small_disk"
fails "too little room for the new version" "the disk is too full: 4 GB have to be free."
check "known before the download" "$(cat "$box/fetched" 2>/dev/null)" ""
rm "$box/small_disk"
pack_small 2.0
touch "$box/no_room"
fails "no room to put a small update together" "the new version could not be put together. Is the disk full?"
check "that makes room again too" "$(ls "$stage" | grep -c new)" 0
rm "$box/no_room"
fresh
needs=99.0 pack 2.0
fails "a version for a newer macOS" "Orbit 2.0 needs macOS 99.0."
fresh
pack 2.0
chmod a-w "$app"
fails "an app that belongs to somebody else" "this copy cannot be changed. Put Orbit in your Applications folder, or get the new version from github.com/DelwoA/Orbit/releases."
check "found out before the download" "$(cat "$box/fetched" 2>/dev/null)" ""
chmod u+w "$app"
chmod a-w "$box/My Apps"
fails "folder that may not be changed" "this copy cannot be changed. Put Orbit in your Applications folder, or get the new version from github.com/DelwoA/Orbit/releases."
chmod u+w "$box/My Apps"
touch "$box/stuck" "$box/running"
update 2>/dev/null &
until_says ready
touch "$stage/reopen"
rm "$box/running"
wait $!
check "the new app cannot be put in place" "$(installed)" 1.0
check "the old one opens again after Restart" "$(cat "$box/opened")" "$app"
rm "$box/stuck"
says_again() { /bin/sleep 0.2; rm -f "$stage/status"; until_says "$1"; }    # so it is still at it now
waiting() {                                                         # an update to 2.0 is ready and waits for the game to quit
	fresh
	pack 2.0
	touch "$box/running"
	update 2>/dev/null &
	until_says ready
}
waiting
echo changed > "$stage/new/Orbit/Orbit.app/Contents/Resources/version"
chflags uchg "$stage/new/Orbit/Orbit.app/Contents/Resources/version"    # it cannot be deleted either
touch "$stage/reopen"
rm "$box/running"
wait $!
chflags nouchg "$stage/new/Orbit/Orbit.app/Contents/Resources/version"
check "changed while it waited" "$(status)" "failed the new version was changed while it waited. Try again."
check "changed while it waited: still the old version" "$(installed)" 1.0
check "and that opens again" "$(cat "$box/opened")" "$app"
check "the game can tell that it was opened again" "$(ls "$stage" | grep -c reopen)" 1
waiting
mkdir "$stage/status.new"                                           # the status cannot be written, as on a full disk
/bin/sleep 0.3
rm "$box/running"
wait $!
check "a status that cannot be written does not stop it" "$(installed)" 2.0
waiting
touch "$box/slow_disk"
rm "$box/running"
until ls -d "$box/My Apps/".orbit.* >/dev/null 2>&1; do /bin/sleep 0.05; done
says_again ready
check "it still gives signs of life during a slow move" "$(status | cut -d' ' -f1)" ready
wait $!
rm "$box/slow_disk"
waiting
touch "$box/no_folder" "$stage/reopen"
rm "$box/running"
wait $!
check "no folder for the swap" "$(status)" "failed $box/My Apps cannot be written to."
check "the game opens again all the same" "$(cat "$box/opened")" "$app"
rm "$box/no_folder"
waiting
touch "$stage/reopen"
wait $!
check "another Orbit stays open after Restart" "$(status)" "failed another Orbit is still open. Quit it, then try again."
check "then the old version opens again" "$(cat "$box/opened") $(installed)" "$app 1.0"
rm "$box/running"
waiting
touch "$box/started_again"
rm "$box/running"
until [[ -e $box/running ]]; do /bin/sleep 0.05; done
says_again ready
check "the game was started again during the move" "$(installed)" 1.0
rm "$box/started_again" "$box/running"
wait $!
check "it waits once more" "$(installed)" 2.0
waiting
touch "$box/pgrep_fails"
rm "$box/running"
says_again ready
check "not knowing whether the game runs counts as running" "$(installed)" 1.0
rm "$box/pgrep_fails"
wait $!
waiting
rm -rf "$app"
rm "$box/running"
wait $!
check "an app that was thrown away does not come back" "$(ls -A "$box/My Apps")" ""
waiting
plutil -replace CFBundleShortVersionString -string 3.0 "$app/Contents/Info.plist"
rm "$box/running"
wait $!
check "a version installed by hand in the meantime stays" "$(plutil -extract CFBundleShortVersionString raw "$app/Contents/Info.plist")" 3.0

exit $failed
