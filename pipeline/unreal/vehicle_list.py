"""Join the measures that vehicles.py left for each vehicle into vehicles.json, with the material slots and the credits.

Usage, from pipeline/: uv run python unreal/vehicle_list.py
"""
import json
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from vehicle_spec import PICTURED, SLOTS, SPEC  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "data/work/unreal/vehicles"

AXES = ("metres; x to the right, y up, the nose at -z (the axes of glTF); the origin on the ground under the middle of the wheels. "
        "`ways` of a lamp is -1 when it shines forwards and 1 when it shines backwards")
NODES = {
    "body": "everything that does not move", "glass": "its windows and clear lamp covers: not for Nanite", "badges": "the makers' badges of the source model: the game may leave them out",
    "wheel_*": "turns about x (forwards is a negative turn about +x), moves up and down with the spring; steers about y", "hub_*": "brake calliper: moves and steers with the wheel but does not turn",
    "door_fr, door_fl": "opens about its own y at the pivot, the driver's is fr: outwards is positive for fr and negative for fl; door_*_glass is below it",
    "steering": "turns about its own y (bars turn with the front wheel, a car's wheel by the steering ratio); with `carries` that wheel moves with it",
    "dials, needle_*": "a needle turns about its own y, -130 to 130 degrees clockwise for the driver; it points up in the model",
    "plate_front, plate_back": "slot `plate` covers one whole picture of 4.55 by 1"}


def main():
    credits = json.loads((ROOT / "pipeline/model_credits.json").read_text())
    vehicles, used = {}, set()
    for name in SPEC:
        file = OUT / f"{name}.json"
        if not file.exists():
            print("missing:", name)
            continue
        v = json.loads(file.read_text())
        c = SPEC[name].get("credit") or credits[name]
        v["credit"] = f"{c['title'].strip(' -')} by {c['author']}, {c['licence']}, {c['url']}; changed for this game"
        vehicles[name] = v
        used |= {s for p in v["parts"].values() for s in p["slots"]}
    slots = {}
    for s in sorted(used):
        if s in SLOTS:
            slots[s] = SLOTS[s]
            continue
        like = PICTURED[s]
        files = next(v["pictures"][s] for v in vehicles.values() if s in v["pictures"])
        slots[s] = {**SLOTS[like["like"]], "like": like["like"], "pictures": files}
        if like.get("tinted"):
            slots[s]["tinted"] = "colour = lerp(rgb, rgb * 1.25 * paint, alpha), all linear; the coat only where alpha is 1"
        else:
            slots[s].pop("paint", None)
    shutil.copy(ROOT / "game/assets/vehicles/plates.png", OUT / "plates.png")
    (OUT / "vehicles.json").write_text(json.dumps(dict(axes=AXES, nodes=NODES, slots=slots, surface="G is roughness, B is metal", plates="plates.png: 4 across, 8 down, invented numbers",
                                                       vehicles=vehicles), indent=1))
    print("wrote vehicles.json:", len(vehicles), "vehicles,", len(slots), "slots,", sum(v["tris"] for v in vehicles.values()), "triangles")


if __name__ == "__main__":
    main()
