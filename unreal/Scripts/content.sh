#!/bin/sh
# Makes everything in unreal/Content again, which is not in git: the map, models, textures, materials and the level.
# Usage: Scripts/content.sh [step ...]    without a step, all of them in this order: world models characters unreal
# The first run downloads several gigabytes for the map (see docs/building.md) and takes hours; one step takes minutes.
set -eu
. "$(dirname "$0")/env.sh"
PIPELINE="$PROJECT_DIR/../pipeline"
run() { (cd "$PIPELINE" && DYLD_FALLBACK_LIBRARY_PATH=/opt/homebrew/lib uv run python "$@"); }
run_with() { # "<package> ..." <script>: with packages that only this script needs
	extra=
	for p in $1; do extra="$extra --with $p"; done
	shift
	(cd "$PIPELINE" && DYLD_FALLBACK_LIBRARY_PATH=/opt/homebrew/lib uv run $extra python "$@")
}
wanted() { [ "$STEPS" = "" ] || case " $STEPS " in *" $1 "*) true ;; *) false ;; esac; }
STEPS="$*"

if wanted world; then
	run build_world.py --unreal
	run unreal/land.py
fi
if wanted models; then
	run unreal/ground_textures.py
	run unreal/basics.py
	run unreal/kit.py
	run unreal/street.py --textures
	run unreal/means.py
	run_with fonttools unreal/sign_fonts.py
	run unreal/storefronts.py
	run unreal/sign_pages.py --workers 2
	run unreal/pack_signs.py
	run unreal/sound_sources.py
	run unreal/sound.py
	run_with "fonttools contourpy" unreal/ui.py
	(cd "$PIPELINE" && "$HERE/gate.sh" blender -b -P unreal/street.py --)
fi
if wanted characters; then
	# Epic's mannequin and its movements. They come with the engine and may be used in Unreal games, but not be put into a public repository.
	mkdir -p "$PROJECT_DIR/Content/Characters"
	cp -R "$UE_ROOT/Templates/TemplateResources/High/Characters/Content/Mannequins" "$PROJECT_DIR/Content/Characters/"
fi
if wanted unreal; then
	"$HERE/python.sh" several.py land parts signs sound ui
fi
