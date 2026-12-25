#!/bin/sh
# Makes everything in unreal/Content again, which is not in git: the map, models, textures, materials and the level.
# Usage: Scripts/content.sh [step ...]    without a step, all of them in this order: world models vehicles people characters unreal
# The first run downloads several gigabytes for the map (see docs/building.md) and takes hours; one step takes minutes.
# Three of the scripts write source code: trees.py the sizes of the plants, inside_build.py those of the goods, vehicle_shapes.py those of the vehicles. Build again when
# git shows a change in them.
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
in_blender() { # <script> [arguments]
	script=$1
	shift
	(cd "$PIPELINE/.." && "$HERE/gate.sh" "${BLENDER:-/opt/homebrew/bin/blender}" -b -P "pipeline/unreal/$script" -- "$@")
}
wanted() { [ "$STEPS" = "" ] || case " $STEPS " in *" $1 "*) true ;; *) false ;; esac; }
STEPS="$*"

if wanted world; then
	for raw in overture osm rasters; do run fetch_$raw.py; done            # what is there already is not fetched again
	run build_world.py --unreal
	run unreal/land.py
fi
if wanted models; then
	run fetch_fonts.py
	run fetch_polyhaven.py
	run unreal/ground_textures.py
	run unreal/basics.py
	run unreal/kit.py
	run unreal/street.py --textures
	run unreal/means.py
	run unreal/trees.py
	run_with fonttools unreal/sign_fonts.py
	run unreal/storefronts.py
	run unreal/sign_pages.py --workers 2
	run unreal/pack_signs.py
	run unreal/sound_sources.py
	run unreal/sound.py
	run_with "fonttools contourpy" unreal/ui.py
	in_blender street.py
	in_blender inside_scans.py
	run unreal/inside_sheets.py
	run unreal/inside_build.py
fi
if wanted vehicles; then
	run fetch_models.py
	run unreal/vehicle_dials.py
	# One start of Blender for each: a bus alone takes gigabytes.
	for name in $(cd "$PIPELINE/unreal" && python3 -B -c "from vehicle_spec import SPEC; print(*SPEC)"); do in_blender vehicles.py "$name"; done
	run unreal/vehicle_list.py
	run unreal/vehicle_shapes.py
fi
if wanted people; then
	run fetch_people.py
	run fetch_movements.py
	run movements.py
	in_blender people_read.py
	run unreal/people_skin.py
	run unreal/people_dress.py
	run unreal/people_beasts.py
	run unreal/people_things.py
	in_blender people_build.py fbx
fi
if wanted characters; then
	# Epic's mannequin and its movements. They come with the engine and may be used in Unreal games, but not be put into a public repository.
	mkdir -p "$PROJECT_DIR/Content/Characters"
	cp -R "$UE_ROOT/Templates/TemplateResources/High/Characters/Content/Mannequins" "$PROJECT_DIR/Content/Characters/"
fi
if wanted unreal; then
	"$HERE/python.sh" several.py land parts trees vehicles signs sound ui people player:dump
	# The player: recorded movements and a body, both on the bones of the mannequin that the line above wrote down.
	run unreal/player.py
	run unreal/player_look.py
	ORBIT_PEOPLE=data/work/unreal/player in_blender people_build.py fbx
	"$HERE/python.sh" player.py clips look
fi
