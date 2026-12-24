"""Download the CC0 Poly Haven textures and models used by the game."""
import concurrent.futures as cf
import json
import urllib.request

from config import GAME, WORK

HEADERS = {"User-Agent": "asset-tool/1.0"}
TEX_2K = ("asphalt_02 asphalt_04 sparse_grass leafy_grass brown_mud_leaves_01 red_laterite_soil_stones "
          "clay_roof_tiles clay_roof_tiles_02 asbestos_sheet_02 plastered_wall_04 white_plaster_02 "
          "worn_mossy_plasterwall concrete_floor_worn_001").split()
TEX_1K = ("forest_leaves_03 concrete_pavers concrete_block_wall grey_plaster_02 corrugated_iron_02 "
          "worn_corrugated_iron box_profile_metal_sheet painted_metal_shutter granite_tile rusty_metal "
          "brown_mud_02 dirty_concrete").split()
MODELS = ("island_tree_01 island_tree_02 island_tree_03 jacaranda_tree shrub_01 shrub_02 shrub_03 shrub_04 "
          "pachira_aquatica_01 grass_medium_01 fern_02 weed_plant_02 street_lamp_01 exterior_aircon_unit "
          "plastic_monobloc_chair_01 concrete_road_barrier large_iron_gate anthurium_botany_01").split()

# Things in the shops and on the street.
GOODS = ("steel_frame_shelves_01 steel_frame_shelves_02 steel_frame_shelves_03 wooden_display_shelves_01 Shelf_01 painted_wooden_shelves wooden_bookshelf_worn "
         "cardboard_box_01 CashRegister_01 ceiling_fan mounted_fluorescent_lights metal_office_desk bananas food_apple_01 food_lime_01 food_pears_asian_01 "
         "food_pomegranate_01 food_avocado_01 food_ginger_01 sweet_potato yellow_onion carrot_cake croissant strawberry_chocolate_cake hamburger_buns "
         "russian_food_cans_01 long_life_food plastic_bottle_gallon oil_tin cleaner_tin_01 multi_cleaner_bottle multi_cleaner_5_litre all_purpose_cleaner "
         "bleach_bottle drain_cleaner leather_cleaner_can lubricant_spray spray_paint_bottles metal_toolbox old_tyre rusted_wheel_rim_01 small_lpg_tank "
         "plastic_crate_01 plastic_crate_02 plastic_crate_03 wooden_crate_01 wooden_crate_02 plastic_container plastic_jerrycan cement_bag compost_bags "
         "wooden_ladder wicker_basket_01 wicker_basket_02 BarberShopChair_01 book_encyclopedia_set_01 decorative_book_set_01 stationery_supplies "
         "binder_notebook classic_laptop television_02 Television_01 boombox gamepad Camera_01 medical_box metal_stool_01 wooden_stool_01 painted_wooden_table "
         "painted_wooden_cabinet metal_trash_can trashbag hand_truck painted_wooden_bench potted_plant_01 potted_plant_02 potted_plant_04 planter_box_01 "
         "planter_pot_clay brass_pot_01 brass_diya_lantern pot_enamel_01 tea_set_01 wall_clock football rubber_boots metal_jug power_box_01 utility_box_01 "
         "water_manhole_cover plastic_broom barrel_03 standing_chalkboard_01 WetFloorSign_01 grass_medium_02 grass_bermuda_01 nettle_plant periwinkle_plant "
         "calathea_orbifolia_01 dry_branches_medium_01 tree_small_02 hanging_picture_frame_01 desk_lamp_arm_01 WoodenChair_01 modular_street_seating "
         "Drill_01 cross_pein_hammer screwdriver combination_wrench handsaw_wood rusted_spade_01 garden_hose_wall_mounted_01 lightbulb_01").split()


def get(url):
    for attempt in range(4):
        try:
            return urllib.request.urlopen(urllib.request.Request(url, headers=HEADERS), timeout=120).read()
        except OSError as err:
            last = err
    raise last


def save(url, path):
    if not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(get(url))


def texture(name, res):
    files = json.loads(get(f"https://api.polyhaven.com/files/{name}"))
    out = GAME / "assets" / "textures" / name
    # diffuse, OpenGL normal, and packed AO/roughness/metal
    for key, short in (("Diffuse", "diff"), ("nor_gl", "nor"), ("arm", "arm")):
        save(files[key][res]["jpg"]["url"], out / f"{short}.jpg")
    return name


def model(name):
    out = WORK / "polyhaven" / name
    kinds = json.loads(get(f"https://api.polyhaven.com/files/{name}"))
    if "gltf" not in kinds:
        return f"{name}: has no glTF file, left out"
    files = kinds["gltf"]["1k"]["gltf"]
    save(files["url"], out / f"{name}.gltf")
    for rel, meta in files["include"].items():
        save(meta["url"], out / rel)
    return name


with cf.ThreadPoolExecutor(8) as pool:
    jobs = [pool.submit(texture, n, "2k") for n in TEX_2K] + [pool.submit(texture, n, "1k") for n in TEX_1K]
    jobs += [pool.submit(model, n) for n in MODELS + GOODS]
    for job in cf.as_completed(jobs):
        print(job.result(), flush=True)
