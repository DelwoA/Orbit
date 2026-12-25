"""Draw dials.png for vehicles.py: the speed on the left (0 to 180 km/h), the engine on the right (0 to 8, thousands of turns a minute).
The needles stand up at 12 o'clock in the model: 0 is at -130 degrees and the end of the scale at +130, clockwise seen by the driver.

Usage, from pipeline/: uv run python unreal/vehicle_dials.py
"""
import math
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "data/work/unreal/vehicles/textures/dials.png"
FONT = ROOT / "game/assets/fonts/Yaldevi_wght.ttf"
N, BIG = 1024, 2


def face(steps, small, label, unit, red=None):
    size = N * BIG
    im = Image.new("RGB", (size, size), (9, 10, 11))
    d = ImageDraw.Draw(im)
    mid = size / 2
    font = ImageFont.truetype(str(FONT), int(size * 0.075))
    little = ImageFont.truetype(str(FONT), int(size * 0.042))

    def at(turn, r):
        a = math.radians(turn - 90)
        return mid + math.cos(a) * r * size, mid + math.sin(a) * r * size
    total = steps * small
    for i in range(total + 1):
        turn = -130 + 260 * i / total
        main = i % small == 0
        ink = (225, 60, 40) if red is not None and i / small >= red else (232, 234, 232)
        d.line([at(turn, 0.470), at(turn, 0.420 if main else 0.445)], fill=ink, width=int(size * (0.009 if main else 0.0045)))
        if main:
            d.text(at(turn, 0.352), label(i // small), font=font, fill=ink, anchor="mm")
    d.text((mid, size * 0.70), unit, font=little, fill=(170, 172, 170), anchor="mm")
    d.ellipse([mid - size * 0.05, mid - size * 0.05, mid + size * 0.05, mid + size * 0.05], fill=(20, 20, 21))
    return im.resize((N, N), Image.LANCZOS)


if __name__ == "__main__":
    sheet = Image.new("RGB", (2 * N, N))
    sheet.paste(face(9, 4, lambda i: str(i * 20), "km/h"), (0, 0))
    sheet.paste(face(8, 2, str, "x 1000 r/min", 6.5), (N, 0))
    OUT.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(OUT)
    print("wrote", OUT.relative_to(ROOT))
