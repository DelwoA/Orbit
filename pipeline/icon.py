"""Draw the app icon: a three-wheeler yellow sun over a road and a palm."""
import math

from PIL import Image, ImageDraw, ImageFilter

from config import GAME

S = 2048
im = Image.new("RGBA", (S, S))
sky = Image.new("RGBA", (S, S))
d = ImageDraw.Draw(sky)
for y in range(S):
    t = y / S
    d.line([(0, y), (S, y)], fill=(int(18 + 235 * t), int(74 + 95 * t), int(92 - 10 * t), 255))
d.ellipse([S * .30, S * .30, S * .74, S * .74], fill=(255, 214, 92, 255))
d.polygon([(0, S * .66), (S, S * .60), (S, S), (0, S)], fill=(14, 58, 48, 255))
d.polygon([(S * .50, S * .635), (S * .56, S * .631), (S * .92, S), (S * .22, S)], fill=(38, 40, 44, 255))
for k in range(4):
    a, b = .67 + .085 * k, .70 + .10 * k
    d.polygon([(S * (.529 + .010 * k), S * a), (S * (.536 + .013 * k), S * a), (S * (.545 + .016 * k), S * b), (S * (.532 + .010 * k), S * b)], fill=(244, 240, 226, 255))
trunk = [(S * (.27 - .10 * (t / 30) ** 2 + .03 * t / 30), S * (.88 - .60 * t / 30)) for t in range(31)]
for i, (x, y) in enumerate(trunk):
    r = S * (.022 - .0003 * i)
    d.ellipse([x - r, y - r, x + r, y + r], fill=(9, 34, 32, 255))
top = trunk[-1]
for a in range(-200, 21, 24):
    pts = []
    for t in range(21):
        u = t / 20
        pts.append((top[0] + math.cos(math.radians(a)) * S * .30 * u, top[1] + math.sin(math.radians(a)) * S * .20 * u + S * .19 * u * u))
    for (x0, y0), (x1, y1), u in zip(pts, pts[1:], [t / 20 for t in range(20)]):
        w = S * .034 * math.sin(math.pi * min(1, u + .12)) + S * .004
        d.line([(x0, y0), (x1, y1)], fill=(9, 34, 32, 255), width=int(w))
mask = Image.new("L", (S, S))
ImageDraw.Draw(mask).rounded_rectangle([S * .098, S * .098, S * .902, S * .902], S * .18, fill=255)
shadow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
shadow.putalpha(mask.filter(ImageFilter.GaussianBlur(S * .012)).point(lambda v: v // 3))
im.alpha_composite(shadow, (0, int(S * .01)))
im.paste(sky, (0, 0), mask)
im.resize((1024, 1024), Image.LANCZOS).save(GAME / "icon.png")
