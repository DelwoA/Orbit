#!/bin/bash
# Makes Orbit.app from the Unreal project: compiles, cooks and packs a Shipping build, and then turns what Unreal makes into the app that players
# have. It signs only for this Mac. release.sh makes a release from it, and docs/unreal-release.md explains both.
#
#   Scripts/package.sh                    everything. Hours the first time, and it waits in the queue of gate.sh
#   Scripts/package.sh --dry-run          prepares the folder and shows the command for Unreal, but does not run it
#   Scripts/package.sh --finish <app>     only the second half, with a copy of an app that Unreal has made before
#
# ORBIT_COMMIT=HEAD (or any commit) takes the source from that commit, which release.sh asks for. PACKAGE is the folder for all of it: it needs
# 60 GB. The version is ProjectVersion in Config/DefaultGame.ini, and nowhere else.
set -euo pipefail
. "$(dirname "$0")/env.sh"

MACOS=15.0                                     # MetalRHI.cpp: shader model 6 needs macOS 15 ...
NOT_ON=("Apple M1")                            # ... and the graphics of an M2 (Apple8). Stands for M1 Pro, Max and Ultra too
ID=io.github.delwoa.orbit                      # these three are what installed copies know the app by, so they stay
NAME=Orbit
LARGEST=$((2 * 1024 * 1024 * 1024))            # GitHub takes no file of 2 GiB or more
PACKAGE=${PACKAGE:-/Volumes/T7-Shield/Orbit/package}
# The folders of Content that get a container of their own, numbered from 1, so that an update brings only the containers that changed. All the rest
# goes into number 0. New ones belong at the end: with another number, every player downloads the container again.
CONTAINERS=(Land Signs "People Characters" Sound "Kit Street Trees Parts Vehicles Inside")

stop() { echo "No app: $1" >&2; exit 1; }

part=all from=
case "${1:-}" in
'') ;;
--dry-run) part=prepare ;;
--finish) part=finish from=${2:?the app that Unreal made} ;;
*) stop "there is no option $1." ;;
esac
mkdir -p "$PACKAGE" || stop "there is no folder $PACKAGE. Set PACKAGE to another one."
STAGE=$PACKAGE/stage APP=$PACKAGE/$NAME.app

# ---- The project, in a folder of its own ----

prepare() {
	[[ $(df -g "$PACKAGE" | awk 'NR == 2 { print $4 }') -ge 60 ]] || stop "less than 60 GB are free at $PACKAGE."
	local source=$PROJECT_DIR
	mkdir -p "$STAGE"
	rm -rf "$STAGE/commit"
	if [[ -n ${ORBIT_COMMIT:-} ]]; then
		mkdir "$STAGE/commit"
		git -C "$PROJECT_DIR/.." archive "$ORBIT_COMMIT" unreal | tar -x -C "$STAGE/commit"
		source=$STAGE/commit/unreal
		git -C "$PROJECT_DIR/.." rev-parse "$ORBIT_COMMIT^{commit}" >"$STAGE/made-from.txt"
	else
		echo "working copy" >"$STAGE/made-from.txt"
	fi
	grep -v '^#' "$source/Scripts/unfinished.txt" >"$STAGE/unfinished.txt" || true
	rsync -rlpc --delete --delete-excluded --exclude-from="$STAGE/unfinished.txt" "$source/Source/" "$STAGE/Source/"
	rsync -rlpc --delete "$source/Config/" "$STAGE/Config/"
	rsync -rlpc --delete "$source/Shaders/" "$STAGE/Shaders/"
	rsync -lpc "$source/Orbit.uproject" "$STAGE/Orbit.uproject"
	# The content is made by scripts and is not in git, so it always comes from the working copy.
	[[ -e $STAGE/Content ]] || ln -s "$PROJECT_DIR/Content" "$STAGE/Content"

	local version
	version=$(version)
	# What only a packaged app needs. Unreal would give a Shipping app a sandbox without network, in which nothing can be updated.
	mkdir -p "$STAGE/Build/Mac/Resources"
	cp "$UE_ROOT/Engine/Build/Mac/Resources/Unrestricted.entitlements" "$STAGE/Build/Mac/Resources/Orbit.entitlements"
	cat >>"$STAGE/Config/DefaultEngine.ini" <<-INI

		[/Script/MacTargetPlatform.XcodeProjectSettings]
		bUseAutomaticCodeSigning=False
		bMacSignToRunLocally=True
		BundleIdentifier=$ID
		PremadeMacEntitlements=(FilePath="/Game/Build/Mac/Resources/Orbit.entitlements")
		ShippingSpecificMacEntitlements=(FilePath="/Game/Build/Mac/Resources/Orbit.entitlements")

		[/Script/MacRuntimeSettings.MacRuntimeSettings]
		VersionInfo=$version
	INI
	containers
}

# Tells Unreal which package goes into which container: a list for each, with one long package name in a line (AssetManager.cpp).
containers() {
	local lists=$STAGE/Build/Chunks ini=$STAGE/Config/DefaultGame.ini number=0 group folder packages
	rm -rf "$lists"
	mkdir -p "$lists"
	cat >>"$ini" <<-INI

		[/Script/UnrealEd.ProjectPackagingSettings]
		bGenerateChunks=True

		[/Script/Engine.AssetManagerSettings]
	INI
	for group in "${CONTAINERS[@]}"; do
		number=$((number + 1))
		for folder in $group; do
			grep -q "^+DirectoriesToAlwaysCook=(Path=\"/Game/$folder\")" "$ini" || stop "DefaultGame.ini does not pack /Game/$folder (DirectoriesToAlwaysCook)."
			[[ -d $STAGE/Content/$folder ]] || stop "there is no folder Content/$folder, which belongs in container $number. Make it, or change CONTAINERS."
			packages=$(cd "$STAGE/Content" && find -H "$folder" -type f \( -name '*.uasset' -o -name '*.umap' \) ! -name '._*' | sed 's|^|/Game/|; s|\.[^./]*$||')
			[[ -n $packages ]] || stop "Content/$folder is empty, and it belongs in container $number. Make its content, or change CONTAINERS."
			echo "$packages" >>"$lists/$number.txt"
		done
		LC_ALL=C sort -o "$lists/$number.txt" "$lists/$number.txt"
		echo "+PackageChunkListFiles=(ChunkId=$number,File=\"Build/Chunks/$number.txt\")" >>"$ini"
		echo "Container $number: $(wc -l <"$lists/$number.txt" | tr -d ' ') packages of $group"
	done
}

version() {
	local v
	v=$(sed -n 's/^ProjectVersion=//p' "$STAGE/Config/DefaultGame.ini")
	[[ $v =~ ^[0-9]+(\.[0-9]+){1,3}$ ]] || stop "ProjectVersion in Config/DefaultGame.ini is no version: $v"
	echo "$v"
}

# ---- Unreal ----

# Without -distribution: that would make an archive for Xcode on the inner disk, and sign with a certificate that Xcode picks.
unreal=("$UE_ROOT/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun -project="$STAGE/Orbit.uproject" -target=Orbit -targetplatform=Mac -clientconfig=Shipping
	-clientarchitecture=arm64 -build -cook -stage -pak -iostore -compressed -package -archive -archivedirectory="$PACKAGE/unreal"
	-nodebuginfo -SkipCookingEditorContent -unattended -utf8output -ubtargs="-MaxParallelActions=$JOBS")

# ---- From Unreal's app to ours ----

set_info() { plutil -replace "$1" "$2" "$3" "$APP/Contents/Info.plist"; }

# What the app and its helper are made from: a commit, "working copy", or "unknown" when Unreal made this app from something else than what lies in STAGE now.
made_from() {
	local note
	note=$(dirname "$1")/made-from.txt
	[[ -f $note ]] && cmp -s "$note" "$STAGE/made-from.txt" && cat "$note" || echo unknown
}

finish() {
	local made=$1 info=$APP/Contents/Info.plist version old key
	version=$(version)
	[[ -f $made/Contents/Info.plist ]] || stop "$made is no app."
	rm -rf "$APP"
	cp -cR "$made" "$APP" 2>/dev/null || { rm -rf "$APP"; cp -R "$made" "$APP"; }

	# Unreal calls the program Orbit-Mac-Shipping. The updater of 0.2.3 and install.sh wait for a process with the name Orbit to end.
	old=$(plutil -extract CFBundleExecutable raw "$info")
	[[ $old == "$NAME" ]] || mv "$APP/Contents/MacOS/$old" "$APP/Contents/MacOS/$NAME"
	set_info CFBundleExecutable -string "$NAME"
	set_info CFBundleName -string "$NAME"
	set_info CFBundleDisplayName -string "$NAME"
	set_info CFBundleIdentifier -string "$ID"
	set_info CFBundleShortVersionString -string "$version"
	set_info CFBundleVersion -string "$version"
	set_info LSMinimumSystemVersion -string "$MACOS"
	set_info LSApplicationCategoryType -string public.app-category.simulation-games
	set_info NSHumanReadableCopyright -string "MIT. Map data © OpenStreetMap contributors, Overture Maps Foundation"
	set_info NSHighResolutionCapable -bool true
	set_info GCSupportsGameMode -bool true
	set_info OrbitMadeFrom -string "$(made_from "$made")"                          # release.sh wants a commit here
	set_info OrbitNotOn -json "[$(printf '"%s",' "${NOT_ON[@]}" | sed 's/,$//')]"    # OrbitUpdate reads it at the start, release.sh for the table
	# Unreal asks for these for every game. Orbit uses no camera, no microphone and no pages without https.
	for key in NSAppTransportSecurity NSCameraUsageDescription NSMicrophoneUsageDescription NSBluetoothAlwaysUsageDescription LSMinimumSystemVersionByArchitecture CFBundleIconName; do
		plutil -remove "$key" "$info" >/dev/null 2>&1 || true
	done

	local icons size
	icons=$(mktemp -d)/$NAME.iconset
	mkdir "$icons"
	for size in 16 32 128 256 512; do
		sips -z $size $size "$PROJECT_DIR/../game/icon.png" --out "$icons/icon_${size}x$size.png" >/dev/null
		sips -z $((size * 2)) $((size * 2)) "$PROJECT_DIR/../game/icon.png" --out "$icons/icon_${size}x$size@2x.png" >/dev/null
	done
	mkdir -p "$APP/Contents/Resources"
	rm -f "$APP/Contents/Resources/Assets.car" "$APP"/Contents/Resources/*.icns     # Unreal's own icon
	iconutil -c icns "$icons" -o "$APP/Contents/Resources/$NAME.icns"
	rm -rf "$(dirname "$icons")"
	set_info CFBundleIconFile -string "$NAME"

	# Unreal's file says that the game collects data about its player. Orbit collects none.
	local privacy=$APP/Contents/Resources/PrivacyInfo.xcprivacy
	[[ ! -f $privacy ]] || plutil -replace NSPrivacyCollectedDataTypes -json '[]' "$privacy"

	# The program that updates the game.
	mkdir -p "$APP/Contents/Helpers"
	local helper=$STAGE/Source/OrbitUpdate/Helper core=$STAGE/Source/OrbitCore
	[[ -d $helper ]] || stop "there is no OrbitUpdate in $STAGE/Source: is it still in Scripts/unfinished.txt?"
	clang++ -std=c++20 -Os -fobjc-arc -fstack-protector-strong -arch arm64 -mmacosx-version-min=$MACOS -Wall -Wextra -Werror -Wno-sign-conversion \
		-I"$core/Public" -I"$helper" "$helper"/*.mm "$core"/Private/Update*.cpp -framework Foundation -framework AppKit -framework Security -lz \
		-Wl,-dead_strip -o "$APP/Contents/Helpers/OrbitUpdater"
	strip -x "$APP/Contents/Helpers/OrbitUpdater"

	find "$APP" \( -name 'Manifest_*' -o -name '*.dSYM' -o -name .DS_Store \) -prune -exec rm -rf {} +    # lists and symbols that Unreal can leave
	chmod -R go-w "$APP"
	check "$version"
	codesign --force --deep --sign - "$APP" 2>/dev/null                          # so that it opens on this Mac
	codesign --verify --deep --strict "$APP"
}

# Stops for anything that must not reach a player.
check() {
	local version=$1 bad packed containers
	# Files that only help developers.
	bad=$(find "$APP" \( -name '*.pdb' -o -name '*.debug' -o -name '*.sym' -o -name '*.map' -o -name '*.log' -o -name '*.py' -o -name '*.cpp' -o -name '*.h' \
		-o -name '*.uproject' -o -name '*.target' -o -name '*.modules' -o -name 'CrashReport*' \) -print)
	[[ -z $bad ]] || stop "these files do not belong in it:"$'\n'"$bad"
	# Text inside the programs too: a path with the name of an account says who made it.
	bad=$(LC_ALL=C grep -rlaF "$HOME/" "$APP" || true)
	[[ -z $bad ]] || stop "these files name the folder $HOME:"$'\n'"$bad"
	[[ $(lipo -archs "$APP/Contents/MacOS/$NAME") == arm64 ]] || stop "the program is not for arm64 alone."
	# The containers are compressed, so what goes into them as it is has to be looked through before.
	bad=$(LC_ALL=C grep -rlaF "$HOME/" "$STAGE/Config" "$STAGE/Content/World/" "$STAGE/Shaders" || true)
	[[ -z $bad ]] || stop "these files go into the containers and name the folder $HOME:"$'\n'"$bad"
	[[ -n $(find "$APP/Contents/UE" -name '*.pak' -print -quit 2>/dev/null) ]] || stop "there is no data of the game in it."

	# Unreal only writes a line into its log when it cannot read a list, and then puts everything into number 0. That would work, but updates would be large.
	containers=$(find "$APP/Contents/UE" -name 'pakchunk*.ucas' ! -name '*optional*' | wc -l | tr -d ' ')
	[[ $containers -eq $((${#CONTAINERS[@]} + 1)) ]] || echo "Careful: there are $containers containers and not $((${#CONTAINERS[@]} + 1)). Look for PackageChunkListFiles in Unreal's log."

	packed=$(cd "$PACKAGE" && zip -qry1X - "$NAME.app" | wc -c | tr -d ' ')
	echo "Orbit $version: $(du -sm "$APP" | cut -f1) MB, about $((packed / 1000000)) MB to download"
	[[ $packed -lt $LARGEST ]] || stop "a release can only have files below 2 GiB. The largest parts: $(find "$APP" -type f -size +50M -exec stat -f '%z %N' {} + | sort -rn | head -5)"
	[[ $packed -lt $((LARGEST * 9 / 10)) ]] || echo "Careful: that is more than nine tenths of what GitHub takes for one file."
}

case $part in
prepare)
	prepare
	echo "Orbit $(version) from $(cat "$STAGE/made-from.txt"), in $STAGE. Unreal would now run:"
	printf '%q ' "$PROJECT_DIR/Scripts/gate.sh" "${unreal[@]}"
	echo ;;
all)
	prepare
	of=$(cat "$STAGE/made-from.txt")                                                  # another run may prepare another commit while this one builds
	rm -rf "$PACKAGE/unreal"
	# xcodebuild fails without a standard input, so it gets an empty one.
	"$PROJECT_DIR/Scripts/gate.sh" "${unreal[@]}" </dev/null
	made=$(find "$PACKAGE/unreal" -maxdepth 3 -name '*.app' -prune)
	[[ -n $made && $(wc -l <<<"$made") -eq 1 ]] || stop "Unreal should have made one app in $PACKAGE/unreal, and there is: ${made:-none}"
	echo "$of" >"$(dirname "$made")/made-from.txt"                                  # only now: a build that failed says nothing about an older app
	finish "$made"
	echo "$APP" ;;
finish)
	[[ -f $STAGE/Config/DefaultGame.ini ]] || stop "there is no project in $STAGE. Run Scripts/package.sh --dry-run first."
	finish "$from"
	echo "$APP" ;;
esac
