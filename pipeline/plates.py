"""Draw 32 number plates in the Sri Lankan style, game/assets/vehicles/plates.png: 4 across, 8 down, 512 x 112 each.

The numbers are invented: every series here starts with O, which is not in use on the roads as far as we know.
"""
import random

from PIL import Image, ImageDraw

from config import GAME
from signs import font

W, H = 512, 112


def plate(rng):
    im = Image.new("RGB", (W, H), (238, 238, 234))
    d = ImageDraw.Draw(im)
    ink = (22, 22, 24)
    d.rounded_rectangle((5, 5, W - 6, H - 6), 9, outline=ink, width=4)
    d.text((44, 38), "WP", font=font(("Rubik_wght.ttf", 600), 30), fill=ink, anchor="mm")
    d.ellipse((33, 60, 55, 82), outline=(150, 120, 60), width=4)
    series = "O" + "".join(rng.choice("ABCDEFGHJKLMNPRSTUVWXYZ") for _ in range(2))
    d.text((W / 2 + 32, H / 2 + 2), f"{series}-{rng.randint(1000, 9999)}", font=font(("Rubik_wght.ttf", 600), 82), fill=ink, anchor="mm")
    return im


def main():
    rng = random.Random(11)
    sheet = Image.new("RGB", (W * 4, H * 8))
    for i in range(32):
        sheet.paste(plate(rng), (i % 4 * W, i // 4 * H))
    sheet.save(GAME / "assets" / "vehicles" / "plates.png", optimize=True)


if __name__ == "__main__":
    main()
