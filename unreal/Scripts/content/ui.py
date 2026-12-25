"""Imports the two pictures of the map that pipeline/unreal/ui.py makes, as /Game/Ui/Sheet and /Game/Ui/Ground.

Scripts/python.sh ui.py
"""
import unreal
from orbit_content import WORK, assets, import_texture

MADE = WORK / "ui"

for name, file in (("Sheet", "sheet.png"), ("Ground", "ground.png")):
    # BC7 because the thin lines and pale colours of a map show the blocks of the smaller formats.
    texture = import_texture(MADE / file, "Ui", name, True, unreal.TextureCompressionSettings.TC_BC7, unreal.TextureGroup.TEXTUREGROUP_UI, tile=False)
    # The map is drawn from 5 km across to a few streets, so it needs its smaller copies, and all of it at once: it is not streamed.
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE)
    texture.set_editor_property("never_stream", True)
    texture.set_editor_property("defer_compression", False)
    assets.save_loaded_asset(texture)
    unreal.log(f"ui.py: {name} {texture.blueprint_get_size_x()} x {texture.blueprint_get_size_y()}")
