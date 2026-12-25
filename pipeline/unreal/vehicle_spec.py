"""What vehicles.py has to know about each source model, and what the material slots look like.

All places are in metres in the axes of Blender: right, front, up.

front: rough direction of the nose in the source. mirror: the source has the driver on the left; Sri Lanka drives on the left, with the driver on
the right. slots: the first pattern that fits the source's material gives the slot; what starts with the vehicle's name keeps its picture.
door: outline of the driver's door from the side (front, up). steer: middle of the steering wheel. grip: the handle. seat: the driver's hips.
rim_share: where the rim ends, as a share of the tyre's radius, for sources that draw tyre and rim in one. kit: (scale, right, front, up) of
the borrowed cabin. centre: how far a lopsided source moves to the right. fair: rounds of evening out dents in the paint. rims: a slot for the wheels
of a source that has one picture for all. fused_wheel: the source's steering wheel hangs together with its column. stretch: width and height, for sources with wrong proportions. plates: (up, front, lean back).
"""

def rows(seat, back, more=()):
    """Hips of the passengers: beside the driver, and three behind."""
    x, y, z = seat
    return [(-x, y, z), *((q, y - back, z + 0.03) for q in (-0.36, 0.0, 0.36)), *more]


SPEC = {
    "tuktuk": dict(
        length=2.70, front=(0, -1), drop="MiniGun", wheels=3, keep_shading=True, rim_share=0.56, tread="small", tyre_width=(0.105, 0.105),
        slots={"tuktuk_body": "Tuk_Bdy_02", "tuktuk_frame": "Body_Metal_03", "tuktuk_cabin": "Interior_Set2", "tuktuk_seats": "TireandSeats", "tuktuk_shield": "Lights_Winshield", "tuktuk_lamps": "LighTex"},
        seat=(0, 0.33, 0.50), passengers=[(-0.32, -0.62, 0.62), (0.0, -0.62, 0.62), (0.32, -0.62, 0.62)], bars=(0.31, 0.80, 1.00), pegs=(0.18, 0.72, 0.36),
        exhaust_at=(-0.30, -1.22, 0.22), plates={"front": (1.05, 1.133, 0.0), "back": (0.56, -1.305, 0.0)}, plate_width=0.34,
        lamps=[("front", 0.44, 1.10, 0.80, -1), ("brake", 0.56, -1.30, 0.66, 1), ("turn", 0.44, 1.08, 1.02, -1), ("turn", 0.56, -1.30, 0.58, 1)]),
    "pulsar": dict(
        length=2.0, front=(0, 1), wheels=2, keep_shading=True, rim_share=0.775, tread="bike", tyre_width=(0.090, 0.110),
        slots={"window_glass": "^glass", "lamp_turn": "luces", "pulsar_bright": "aluminio_0", "pulsar_frame": "aluminio", "pulsar_rubber": "caucho", "pulsar_panels": "plastico_0", "pulsar_plastic": "plastico"},
        seat=(0, -0.40, 0.76), passengers=[(0, -0.68, 0.82)], bars=(0.35, 0.34, 0.99), pegs=(0.16, -0.22, 0.42),
        fork=dict(box=((-0.6, 0.268, 0.28), (0.6, 0.95, 1.4)), at=(0, 0.40, 0.93), axis=(0, -0.43, 0.90)),
        exhaust_at=(0.17, -0.78, 0.44), plates={"back": (0.66, -0.915, 0.35)}, plate_width=0.22,
        lamps=[("front", 0, 0.70, 0.86, -1), ("brake", 0, -0.90, 0.84, 1), ("turn", 0.2, 0.52, 0.89, -1)]),
    "scooter": dict(                                        # a scan: vehicle_scan.py takes it apart
        source="vespa", length=1.80, front=(0, 1), wheels=2, keep_shading=True, rim_share=0.60, tread="small", tyre_width=(0.090, 0.090),
        slots={"scooter_body": "."}, seat=(0, -0.20, 0.78), passengers=[(0, -0.50, 0.82)], bars=(0.29, 0.28, 1.03), pegs=(0.15, 0.17, 0.37), exhaust_at=(0.15, -0.62, 0.20),
        plates={"back": (0.45, -0.81, 0.42)}, plate_width=0.22, lamps=[("front", 0, 0.47, 1.07, -1), ("brake", 0, -0.83, 0.61, 1)],
        credit=dict(title="Vespa px125", author="alban", licence="CC BY 4.0", url="https://sketchfab.com/3d-models/vespa-px125-d8d0022e70d048b4a87f7248655f73bf")),
    "bus": dict(
        length=10.4, front=(1, 0), mirror=True, drop="1616862037160", wheels=4, stretch=(1, 1.12), centre=0.07, refine=1, tread="truck", tyre_width=(0.255, 0.235), twin=True, heavy=True, clearance=0.30,
        slots={"bus_wheels": r"^material(_4)?$", "rubber_seal": "rezina", "window_glass": "^glass", "chrome": "chrome", "trim_gloss": "^light$", "seat": "^seat", "trim": "wood",
               "car_paint": r"^standard$|^standard11111$", "paint_two": r"^standard21$", "lamp_turn": r"^standard111$", "paint_three": r"^standard2$", "lamp_brake": r"^standard1111$",
               "metal_dark": "metall|material_7", "plastic_dark": "black|standard"},
        rim_share=0.62, steer=(0.67, 4.43, 1.29), rim=0.23, column=(0, -0.62, 0.78), dials=(0.24, 0.02, 0.34), belt=1.27, seat=(0.67, 3.92, 1.05), grip=(3.6, 1.0), one_door=True,
        door=[(3.46, 0.9), (3.46, 2.2), (4.53, 2.2), (4.53, 0.9)], passengers=[], plates={"front": (0.38, 5.155, 0.0), "back": (0.69, -5.124, 0.0)},
        lamps=[]),
    "lorry": dict(
        length=5.9, front=(0, 1), mirror=True, wheels=4, stretch=(0.78, 0.86), tread="truck", tyre_width=(0.215, 0.205), twin=True, heavy=True, clearance=0.33, letters=(2.6, 1.1, 1.5),
        slots={"lorry_body": "DefaultMaterial"}, rim_share=0.60, rims="alloy",
        steer=(0.66, 2.19, 1.70), rim=0.235, column=(0, -0.55, 0.83), old_wheel=True, dials=(0.20, 0.03, 0.30), belt=1.4, seat=(0.68, 1.78, 1.3), grip=(1.5, 1.26),
        door=[(1.3, 1.02), (1.3, 2.36), (2.17, 2.36), (2.3, 2.28), (2.45, 2.05), (2.62, 1.72), (2.7, 1.5), (2.72, 1.02)],
        passengers=[(-0.68, 1.78, 1.3), (0, 1.74, 1.3)], plates={"front": (0.57, 2.908, 0.0), "back": (0.62, -2.717, 0.0)},
        lamps=[]),
    "van": dict(
        length=3.3, front=(-0.77, -0.64), drop="Zemin", mirror=True, wheels=4, tread="old", tyre_width=(0.150, 0.150), discs="front", clearance=0.20, live_axle=True,
        slots={"car_paint": "S_Boya", "rubber": "Tires", "alloy": "^Rims", "window_glass": "Material_326", "chrome": "Chrome|mirror", "van_lamp_turn": "Signal", "van_lamp_front": "Lights",
               "van_lamp_brake": "Stop", "lamp_brake": "^material$", "lamp_turn": "^10_-", "plastic_dark": "^Black|13_-|Gray|08_-"},
        steer=(0.34, 1.09, 1.2), old_wheel=True, column=(0, -0.70, 0.71), dials=(0.17, 0.05, 0.27), seat=(0.36, 0.84, 0.88), floor=0.7, grip=(0.61, 1.07), dash=(0.64, 1.42, 1.13, 0.80),
        door=[(0.5, 0.68), (0.455, 0.75), (0.445, 1.0), (0.45, 1.16), (0.475, 1.21), (0.47, 1.655), (0.95, 1.65), (1.03, 1.61), (1.15, 1.49), (1.3, 1.31), (1.4, 1.17), (1.43, 1.05), (1.45, 0.8), (1.45, 0.68)],
        passengers=rows((0.36, 0.84, 0.88), 0.95, [(q, -1.0, 0.92) for q in (-0.36, 0.0, 0.36)]), plates={"front": (0.47, 1.562, 0.0), "back": (0.90, -1.544, 0.10)},
        lamps=[("reverse", 0.60, -1.55, 0.72, 1), ("brake", 0.60, -1.55, 0.85, 1), ("turn", 0.60, -1.55, 0.95, 1)]),
    "corolla_e80": dict(
        length=4.18, front=(0, -1), stretch=(1, 1.09), wheels=4, refine=1, refine_slots=["car_paint", "window_glass", "plastic_dark"], tread="old", tyre_width=(0.165, 0.165), discs="front", clearance=0.18,
        slots={"car_paint": "^body", "alloy": "velg", "chrome": "chrome|mirror", "lamp_front": "bohlam", "lamp_glass": "headlights", "lamp_brake": "stoplamp", "lamp_turn": "^sign", "window_glass": "^glass",
               "plastic_dark": "black|underbody", "rubber": "^material", "trim": "^interior"}, red_behind=True, cabin_split="trim",
        floor=0.27, steer=(0.33, 0.34, 0.87), old_wheel=True, dials=(0.14, 0.05, 0.29), seat=(0.33, 0.05, 0.49), grip=(-0.09, 0.75),
        door=[(-0.19, 0.28), (-0.185, 0.5), (-0.2, 0.68), (-0.225, 0.86), (-0.265, 1.0), (-0.325, 1.222), (0.22, 1.222), (0.27, 1.19), (0.5, 0.99), (0.7, 0.81), (0.77, 0.76), (0.8, 0.6), (0.805, 0.46), (0.8, 0.28)],
        passengers=rows((0.33, 0.05, 0.49), 0.80), plates={"front": (0.43, 2.095, 0.0), "back": (0.62, -1.987, 0.0)},
        lamps=[("front", 0.50, 1.97, 0.64, -1), ("turn", 0.68, -2.0, 0.66, 1), ("reverse", 0.45, -2.0, 0.66, 1)]),
    "corolla_e70": dict(
        length=4.23, front=(0, 1), mirror=True, wheels=4, tread="old", tyre_width=(0.170, 0.170), discs="front", clearance=0.18, live_axle=True, rim_share=0.70,
        slots={"corolla_e70_body": "Material_83", "alloy": "Aluminium", "corolla_e70_lamp_front": "Glass_Clear|Material_57", "corolla_e70_lamp_brake": "Material_54", "window_glass": "Material_53", "rubber": "Plane007",
               "plastic_dark": "Acrylic|Material_56", "chrome": "Material_55"},
        steer=(0.39, 0.46, 0.9), old_wheel=True, dials=(0.12, 0.05, 0.29), seat=(0.37, 0.07, 0.52), grip=(0.02, 0.79),
        door=[(-0.14, 0.36), (-0.13, 0.62), (-0.145, 0.85), (-0.165, 1.1), (-0.18, 1.313), (0.31, 1.313), (0.52, 1.11), (0.7, 0.97), (0.79, 0.9), (0.83, 0.8), (0.835, 0.6), (0.825, 0.45), (0.8, 0.36)],
        passengers=rows((0.37, 0.07, 0.52), 0.80), plates={"front": (0.45, 2.102, 0.0), "back": (0.69, -1.942, 0.0)},
        lamps=[("turn", 0.62, 2.10, 0.45, -1), ("turn", 0.70, -2.0, 0.72, 1), ("reverse", 0.45, -2.0, 0.72, 1)]),
    "micra": dict(
        length=4.0, front=(-1, 0), drop="ground_occlu", mirror=True, wheels=4, refine=1, tread="car", tyre_width=(0.205, 0.205), discs="front", clearance=0.17,
        slots={"car_paint": "^material$", "alloy": "^alloy", "lamp_brake": "LightGlassRed|light_rear", "lamp_glass": "^LightGlass", "lamp_front": "^Lights|light_fog|light_chev", "lamp_turn": "light_orange",
               "plastic_dark": "^CarPlastics$|plastics_gum|Secondary|light_black|material_21|BlackMatte|glass_dotted", "trim_gloss": "Glossy", "window_glass": "^Glass", "chrome": "Chromes", "rubber": "wheelgroup", "trim": "^Interior"},
        cabin_split="trim", steer=(0.32, 0.36, 0.92), dials=(0.17, 0.05, 0.28), seat=(0.36, 0.0, 0.56), grip=(-0.15, 0.865),
        door=[(-0.34, 0.315), (-0.32, 0.5), (-0.325, 0.75), (-0.34, 0.9), (-0.375, 1.05), (-0.41, 1.3), (-0.42, 1.38), (0.0, 1.365), (0.2, 1.31), (0.45, 1.2), (0.64, 1.105), (0.7, 0.98), (0.74, 0.9), (0.755, 0.7), (0.74, 0.5), (0.7, 0.315)],
        passengers=rows((0.36, 0.0, 0.56), 0.80), plates={"front": (0.45, 2.00, 0.0), "back": (0.83, -1.947, 0.28)},
        lamps=[("turn", 0.72, -1.85, 0.95, 1), ("reverse", 0.60, -1.9, 0.95, 1)]),
    "tucson": dict(
        length=4.48, front=(0, -1), mirror=True, wheels=4, refine=1, tread="car", tyre_width=(0.235, 0.235), discs="all", clearance=0.21,
        slots={"car_paint": "varnish", "rubber": "wheel_rubber", "window_glass": "^glass", "chrome": "chrome|mirror", "alloy_dark": "metal_dark", "alloy": "^metal", "lamp_brake": "brakelights", "lamp_front": "front_lamps",
               "lamp_reverse": "rearlights_white", "lamp_turn": "blinker", "plastic_dark": "black_plastic|panel", "seat": "sits", "caliper": "^brakes", "trim": "^interior"},
        steer=(0.45, 0.44, 1.06), dials=(0.17, 0.05, 0.28), seat=(0.42, 0.05, 0.66), grip=(-0.08, 0.97),
        door=[(-0.265, 0.4), (-0.26, 0.8), (-0.275, 1.0), (-0.28, 1.15), (-0.32, 1.53), (-0.05, 1.525), (0.15, 1.48), (0.35, 1.39), (0.55, 1.255), (0.7, 1.15), (0.78, 1.08), (0.79, 0.95), (0.8, 0.8), (0.76, 0.6), (0.75, 0.4)],
        passengers=rows((0.42, 0.05, 0.66), 0.85), plates={"front": (0.44, 2.24, 0.0), "back": (0.73, -2.206, 0.0)}, lamps=[("reverse", 0.60, -2.15, 0.85, 1), ("turn", 0.75, -2.1, 0.95, 1)]),
    "sportage": dict(
        length=4.44, front=(0, -1), wheels=4, refine=1, rim_share=0.715, tread="car", tyre_width=(0.225, 0.225), discs="all", clearance=0.20,
        slots={"car_paint": "ethihad_gold|DoorFrRigh", "lamp_brake": "Translucent_Glass_Gray$", "lamp_glass": "Translucent_Glass_Gray_1|Glass_lights", "lamp_front": "lamp__car", "window_glass": "window_glass",
               "alloy_dark": "DARK", "alloy": "matte1|^Wheel", "chrome": "chrome", "trim": "Interior", "rubber": "wheel_rb", "metal_dark": "motor", "plastic_dark": "."},
        floor=0.42, kit=(1.0, 0.02, -0.12, 0.13), steer=(0.34, 0.25, 1.05), dials=(0.17, 0.05, 0.28), seat=(0.37, -0.12, 0.69), grip=(-0.09, 1.0),
        door=[(-0.275, 0.41), (-0.25, 0.65), (-0.25, 0.9), (-0.265, 1.1), (-0.305, 1.51), (0.0, 1.5), (0.17, 1.46), (0.33, 1.4), (0.5, 1.29), (0.66, 1.19), (0.82, 1.1), (0.84, 1.0), (0.845, 0.75), (0.83, 0.55), (0.81, 0.41)],
        passengers=rows((0.37, -0.12, 0.69), 0.77), plates={"front": (0.47, 2.22, 0.0), "back": (0.68, -2.188, 0.0)},
        lamps=[("turn", 0.72, 2.05, 0.90, -1), ("turn", 0.72, -2.1, 1.0, 1), ("reverse", 0.62, -2.1, 1.0, 1)]),
    "chr": dict(
        length=4.39, front=(0, -1), mirror=True, wheels=4, refine=1, tread="car", tyre_width=(0.225, 0.225), discs="all", clearance=0.18,
        slots={"car_paint": "carpaint", "chrome": "chrome|mirror|logo", "alloy_dark": "rim_second", "brake_metal": "brakedisk", "alloy": "^material|mattemetal", "trim": "interior", "lamp_glass": "clearglass", "lamp_brake": "redglass",
               "lamp_turn": "orangeglass", "rubber": "^tire", "window_glass": "windowglass", "plastic_dark": "^black"},
        steer=(0.337, 0.287, 1.046), column=(0, -0.938, 0.347), fused_wheel=True, dials=(0.177, 0.09, 0.28), seat=(0.37, -0.04, 0.68), deep=0.34, grip=(-0.16, 1.0),
        door=[(-0.36, 0.54), (-0.36, 0.9), (-0.37, 1.15), (-0.42, 1.46), (-0.1, 1.465), (0.1, 1.43), (0.3, 1.36), (0.55, 1.24), (0.75, 1.13), (0.8, 1.08), (0.84, 0.95), (0.8, 0.75), (0.72, 0.6), (0.66, 0.46)],
        passengers=rows((0.37, -0.04, 0.68), 0.80), plates={"front": (0.46, 2.175, 0.0), "back": (0.96, -2.111, 0.16)}, lamps=[("front", 0.68, 2.0, 0.85, -1), ("reverse", 0.62, -2.05, 0.55, 1), ("turn", 0.75, -2.0, 1.05, 1)]),
    "sedan": dict(
        length=4.40, front=(0, -1), wheels=4, refine=2, fair=6, tread="car", tyre_width=(0.205, 0.205), discs="all", clearance=0.17,
        slots={"car_paint": "Clearcoat", "alloy": "Alloy", "rubber": "Tires", "trim_gloss": "Metallic_Black", "plastic_dark": "Black", "lamp_brake": "Chrome_Red", "chrome": "Chrome|Mirror", "window_glass": "Windows", "sedan_grille": "Grill"},
        floor=0.3, strip=(0.8, 1.06), kit=(0.98, 0.0, -0.02, -0.08), steer=(0.31, 0.33, 0.82), dials=(0.17, 0.05, 0.27), seat=(0.36, -0.02, 0.47), grip=(-0.04, 0.81),
        door=[(-0.16, 0.3), (-0.14, 0.37), (-0.17, 0.6), (-0.2, 0.85), (-0.235, 1.0), (-0.3, 1.3), (0.0, 1.265), (0.16, 1.22), (0.4, 1.12), (0.6, 1.02), (0.79, 0.915), (0.825, 0.8), (0.835, 0.6), (0.82, 0.4), (0.8, 0.3)],
        passengers=rows((0.36, -0.02, 0.47), 0.80), plates={"front": (0.33, 2.157, 0.0), "back": (0.53, -2.194, 0.26)},
        lamps=[("front", 0.66, 2.0, 0.68, -1), ("turn", 0.72, 1.95, 0.66, -1), ("turn", 0.75, -2.05, 0.85, 1), ("reverse", 0.60, -2.1, 0.80, 1)]),
}
# On the benches of the model, which go up towards the back. The wall is 1.05 m from the middle, so shoulders have to stay within that.
SPEC["bus"]["passengers"] = [(x, y, z) for y, z in ((2.95, 1.19), (2.35, 1.13), (1.80, 0.98), (1.07, 0.98), (0.39, 0.98), (-0.34, 0.98), (-1.05, 1.13), (-1.72, 1.38), (-2.41, 1.38))
                             for x in (-0.78, -0.35, 0.35, 0.78)]

GLASS = ["window_glass", "lamp_glass", "tuktuk_shield"]

# Linear colour, roughness, metal, and what else the importer needs. `paint`: takes the colour of the vehicle. `glows`: is switched on and off.
SLOTS = {
    "car_paint": dict(colour=(0.60, 0.61, 0.62), roughness=0.32, metallic=0.0, coat=1.0, paint=True),
    "paint_two": dict(colour=(0.42, 0.030, 0.025), roughness=0.34, metallic=0.0, coat=1.0),
    "paint_three": dict(colour=(0.70, 0.27, 0.02), roughness=0.34, metallic=0.0, coat=1.0),
    "trim_gloss": dict(colour=(0.010, 0.010, 0.011), roughness=0.12, metallic=0.0, coat=1.0),
    "chrome": dict(colour=(0.62, 0.62, 0.61), roughness=0.10, metallic=1.0),
    "alloy": dict(colour=(0.46, 0.47, 0.48), roughness=0.30, metallic=0.9),
    "alloy_dark": dict(colour=(0.055, 0.056, 0.060), roughness=0.34, metallic=0.7),
    "metal_dark": dict(colour=(0.060, 0.058, 0.055), roughness=0.55, metallic=0.8),
    "brake_metal": dict(colour=(0.30, 0.29, 0.28), roughness=0.38, metallic=1.0),
    "caliper": dict(colour=(0.35, 0.02, 0.015), roughness=0.45, metallic=0.0),
    "window_glass": dict(colour=(0.030, 0.040, 0.038), roughness=0.03, metallic=0.0, opacity=0.38),
    "lamp_glass": dict(colour=(0.80, 0.82, 0.84), roughness=0.05, metallic=0.0, opacity=0.18),
    "lamp_front": dict(colour=(0.62, 0.63, 0.64), roughness=0.12, metallic=0.4, glows=(1.0, 0.86, 0.66)),
    "lamp_brake": dict(colour=(0.26, 0.006, 0.006), roughness=0.14, metallic=0.0, coat=1.0, glows=(1.0, 0.02, 0.01)),
    "lamp_turn": dict(colour=(0.55, 0.16, 0.010), roughness=0.14, metallic=0.0, coat=1.0, glows=(1.0, 0.30, 0.02)),
    "lamp_reverse": dict(colour=(0.60, 0.60, 0.60), roughness=0.14, metallic=0.0, coat=1.0, glows=(1.0, 0.95, 0.88)),
    "rubber": dict(colour=(0.018, 0.018, 0.019), roughness=0.88, metallic=0.0),
    "rubber_seal": dict(colour=(0.012, 0.012, 0.012), roughness=0.70, metallic=0.0),
    "plastic_dark": dict(colour=(0.022, 0.022, 0.023), roughness=0.55, metallic=0.0),
    "seat": dict(colour=(0.060, 0.056, 0.054), roughness=0.85, metallic=0.0),
    "trim": dict(colour=(0.085, 0.080, 0.075), roughness=0.75, metallic=0.0),
    "canvas": dict(colour=(0.020, 0.020, 0.021), roughness=0.80, metallic=0.0),
    "underside": dict(colour=(0.028, 0.026, 0.024), roughness=0.90, metallic=0.0),
    "plate": dict(colour=(1, 1, 1), roughness=0.35, metallic=0.0, picture="plates.png"),
    "dial": dict(colour=(1, 1, 1), roughness=0.30, metallic=0.0, picture="textures/dials.png", glows=(0.8, 0.9, 1.0)),
}
# Slots with a picture of their own: which plain slot they behave like, and whether the paint of the vehicle goes into it (alpha says where).
PICTURED = {
    "scooter_body": dict(like="car_paint", tinted=True),
    "tuktuk_body": dict(like="car_paint", tinted=True), "tuktuk_frame": dict(like="metal_dark"), "tuktuk_cabin": dict(like="plastic_dark"), "tuktuk_seats": dict(like="seat"),
    "tuktuk_shield": dict(like="window_glass"), "tuktuk_lamps": dict(like="lamp_front"),
    "pulsar_bright": dict(like="alloy"), "pulsar_frame": dict(like="metal_dark"), "pulsar_rubber": dict(like="rubber"), "pulsar_panels": dict(like="car_paint"), "pulsar_plastic": dict(like="plastic_dark"),
    "lorry_body": dict(like="car_paint", tinted=True), "corolla_e70_body": dict(like="car_paint", tinted=True), "corolla_e70_lamp_front": dict(like="lamp_front"), "corolla_e70_lamp_brake": dict(like="lamp_brake"),
    "van_lamp_turn": dict(like="lamp_turn"), "van_lamp_front": dict(like="lamp_front"), "van_lamp_brake": dict(like="lamp_brake"), "sedan_grille": dict(like="plastic_dark"),
}
