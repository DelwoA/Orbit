"""Write unreal/Source/OrbitCore/Private/VehicleShapes.cpp from data/work/unreal/vehicles/vehicles.json, so that the driving and the models
agree on where the wheels are. Run it after vehicles.py. With --check it only says whether the two still agree.

Usage, from pipeline/: uv run python unreal/vehicle_shapes.py [--check]
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "data/work/unreal/vehicles/vehicles.json"
TARGET = ROOT / "unreal/Source/OrbitCore/Private/VehicleShapes.cpp"

# In the order of Kind in VehicleTable.h.
KINDS = ["tuktuk", "pulsar", "bus", "lorry", "van", "corolla_e80", "corolla_e70", "micra", "tucson", "sportage", "chr", "sedan"]
# No model yet: measures of a common 110 cc scooter.
SCOOTER = {"size": [0.68, 1.16, 1.81], "wheels": [{"at": [0, 0.215, -0.62], "radius": 0.215, "width": 0.09}, {"at": [0, 0.215, 0.63], "radius": 0.215, "width": 0.09}],
           "driver": [0, 0.78, 0.18], "passengers": [[0, 0.82, 0.50]], "exhaust": [0.16, 0.30, 0.80],
           "lamps": [{"use": "front", "at": [0, 0.98, -0.62], "ways": -1}, {"use": "brake", "at": [0, 0.68, 0.88], "ways": 1}],
           "plates": {"back": {"at": [0, 0.52, 0.90]}}}
WHEELS = ["wheel_fl", "wheel_fr", "wheel_fc", "wheel_rl", "wheel_rr", "wheel_rc"]


def number(x):
    text = f"{x:.4f}".rstrip("0").rstrip(".")
    return "0" if text in ("", "-0") else f"{text}f" if "." in text else text


def vec(v):
    return "{" + ", ".join(number(x) for x in v) + "}"


def entry(name, v):
    wheels = sorted(v["wheels"], key=lambda w: WHEELS.index(w["name"])) if "name" in v["wheels"][0] else v["wheels"]
    ident = name.replace("_", "")
    plates = v["plates"]
    # Forwards is -z in the model; LampUse and Lamp in VehicleTable.h say 1 for forwards.
    lamps = ", ".join(f"{{LampUse::{q['use'].capitalize()}, {vec(q['at'])}, {-q['ways']}}}" for q in v["lamps"])
    lists = [f"constexpr Vec3 {ident}Seats[] = {{{', '.join(vec(p) for p in v['passengers'])}}};" if v["passengers"] else None,
             f"constexpr Lamp {ident}Lamps[] = {{{lamps}}};"]
    row = (f"\t{{\"{name}\", {vec(v['size'])}, {len(wheels)}, {{{{{', '.join('{' + vec(w['at']) + ', ' + number(w['radius']) + ', ' + number(w['width']) + '}' for w in wheels)}}}}},\n"
           f"\t\t{vec(v['driver'])}, {ident + 'Seats' if v['passengers'] else '{}'}, {vec(v['exhaust'])}, {ident}Lamps, {'true' if 'front' in plates else 'false'}, "
           f"{vec(plates['front']['at']) if 'front' in plates else '{}'}, {vec(plates['back']['at'])}}},")
    return [q for q in lists if q], row


def write():
    vehicles = json.loads(SOURCE.read_text())["vehicles"]
    missing = [k for k in KINDS if k not in vehicles]
    if missing:
        sys.exit(f"vehicles.json has no {', '.join(missing)}: run vehicles.py for them first")
    lists, rows = [], []
    for name in [*KINDS, "scooter"]:
        a, b = entry(name, vehicles.get(name, SCOOTER) if name != "scooter" else SCOOTER)
        lists += a
        rows.append(b)
    return "\n".join([
        "// Made by pipeline/unreal/vehicle_shapes.py from data/work/unreal/vehicles/vehicles.json. Do not edit.",
        '#include "OrbitCore/VehicleTable.h"', "", "namespace orbit::vehicle", "{", "namespace", "{", *lists, "", "const VehicleShape Shapes[] = {", *rows, "};",
        "static_assert(std::size(Shapes) == static_cast<size_t>(Kind::Count));", "}", "",
        "const VehicleShape& shape(Kind kind) { return Shapes[static_cast<size_t>(kind)]; }", "}", ""])


if __name__ == "__main__":
    text = write()
    if "--check" in sys.argv:
        same = TARGET.exists() and TARGET.read_text() == text
        print("the driving and the models agree" if same else "VehicleShapes.cpp is out of date: run vehicle_shapes.py")
        sys.exit(0 if same else 1)
    TARGET.write_text(text)
    print("wrote", TARGET.relative_to(ROOT))
