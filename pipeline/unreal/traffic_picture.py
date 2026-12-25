"""Draws the traffic and the people of one place from above, from the log that a test program writes.

    cd unreal
    ORBIT_TRAFFIC_LOG=Intermediate/traffic.log ORBIT_ONLY="roadnet traffic crowd vehicle" ORBIT_TEST_OUT=Intermediate/CoreTests/traffic \
        Scripts/test_core.sh traffic_preview
    cd ../pipeline
    uv run python unreal/traffic_picture.py ../unreal/Intermediate/traffic.log ../data/work/unreal/traffic/clock 20 40 60
    uv run python unreal/traffic_picture.py <log> <picture name> trails 0 120       where everybody went between two seconds
    uv run python unreal/traffic_picture.py <log> <picture name> strip 60 2 6       six pictures side by side, two seconds apart
"""

import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw

SIZE = 1100
FINE = 2                                                    # drawn twice as large and made smaller, for smooth edges
# By the number of the kind in VehicleTable.h.
PAINT = [(214, 60, 48), (40, 40, 46), (190, 28, 34), (226, 150, 40), (236, 236, 232), (170, 178, 186), (120, 150, 176), (90, 160, 200),
         (70, 90, 120), (150, 60, 60), (230, 230, 235), (110, 120, 110), (40, 40, 46)]
CLOTHES = [(200, 90, 60), (70, 110, 180), (240, 240, 240), (230, 180, 70), (110, 150, 90), (150, 90, 150), (90, 90, 100), (220, 130, 150)]


def read(path):
    still, frames = {"road": [], "house": [], "crossing": [], "stop": []}, []
    area = (0, 0, 100)
    for line in open(path):
        word, *rest = line.split()
        v = [float(x) for x in rest]
        if word == "area":
            area = tuple(v)
        elif word == "time":
            frames.append({"t": v[0], "car": [], "light": [], "person": []})
        elif word in still:
            still[word].append(v)
        elif frames and word in frames[-1]:
            frames[-1][word].append(v)
    return area, still, frames


class Picture:
    def __init__(self, area, size=SIZE):
        self.size = size * FINE
        self.x, self.z, self.reach = area
        self.scale = self.size / (2 * self.reach)
        self.image = Image.new("RGB", (self.size, self.size), (150, 158, 118))
        self.draw = ImageDraw.Draw(self.image)

    def at(self, x, z):
        return (x - self.x + self.reach) * self.scale, (z - self.z + self.reach) * self.scale

    def box(self, x, z, angle, length, width, paint, edge=None):
        c, s = math.cos(angle), math.sin(angle)
        corners = [self.at(x + c * a * length / 2 - s * b * width / 2, z + s * a * length / 2 + c * b * width / 2) for a, b in ((1, 1), (1, -1), (-1, -1), (-1, 1))]
        self.draw.polygon(corners, fill=paint, outline=edge)

    def dot(self, x, z, radius, paint):
        a, b = self.at(x, z)
        r = radius * self.scale
        self.draw.ellipse((a - r, b - r, a + r, b + r), fill=paint)

    def ground(self, still):
        for wider, paint in ((1.6, (176, 166, 142)), (0, (92, 92, 96))):
            for width, _rank, *line in still["road"]:
                points = [self.at(*p) for p in zip(line[::2], line[1::2])]
                w = (width + wider) * self.scale
                self.draw.line(points, fill=paint, width=round(w), joint="curve")
                for a, b in (points[0], points[-1]):
                    self.draw.ellipse((a - w / 2, b - w / 2, a + w / 2, b + w / 2), fill=paint)
        for x, z, half_x, half_z, angle in still["house"]:
            self.box(x, z, angle, half_x * 2, half_z * 2, (196, 178, 160), (150, 130, 112))
        for x, z, ax, az, width, zebra in still["crossing"]:
            if not zebra:
                continue
            for k in range(int(width / 0.9)):
                off = (k + 0.5) * 0.9 - width / 2
                self.box(x - az * off, z + ax * off, math.atan2(az, ax), 2.6, 0.45, (232, 232, 226))
        for x, z in still["stop"]:
            self.dot(x, z, 0.8, (60, 90, 200))

    def moment(self, frame):
        for x, z, colour in frame["light"]:
            self.dot(x, z, 0.9, ((220, 40, 40), (240, 180, 40), (40, 200, 80))[int(colour)])
        for _id, kind, role, x, z, angle, length, width, speed, brake, left, right, horn, doors in frame["car"]:
            c, s = math.cos(angle), math.sin(angle)
            parked = role >= 5
            self.box(x, z, angle, length, width, tuple(v // 2 + 60 for v in PAINT[int(kind)]) if parked else PAINT[int(kind)], (20, 20, 20))
            self.box(x + c * length * 0.2, z + s * length * 0.2, angle, min(length * 0.12, 0.6), width * 0.8, (60, 80, 95))
            if parked:
                continue
            for side, on in ((1, right), (-1, left)):
                if brake:
                    self.dot(x - c * length / 2 - s * side * width * 0.35, z - s * length / 2 + c * side * width * 0.35, 0.28, (255, 40, 30))
                if on:
                    for end in (-1, 1):
                        self.dot(x + c * end * length / 2 - s * side * width / 2, z + s * end * length / 2 + c * side * width / 2, 0.35, (255, 170, 20))
            if horn:
                a, b = self.at(x, z)
                r = 3.2 * self.scale
                self.draw.ellipse((a - r, b - r, a + r, b + r), outline=(255, 230, 90), width=3)
        for _id, kind, x, z, angle, speed, action, clothes, umbrella in frame["person"]:
            if umbrella:
                self.dot(x, z, 0.55, CLOTHES[int(clothes) % 8])
            else:
                self.box(x, z, angle, 0.32, 0.62, CLOTHES[int(clothes) % 8] if kind < 6 else (150, 110, 70), (30, 30, 30))
                self.dot(x, z, 0.16, (50, 35, 28))

    def save(self, path):
        self.done().save(path)
        print(path)

    def done(self):
        return self.image.resize((self.size // FINE, self.size // FINE), Image.LANCZOS)


def main():
    log, name, *rest = sys.argv[1:]
    area, still, frames = read(log)
    Path(name).parent.mkdir(parents=True, exist_ok=True)
    if rest and rest[0] == "trails":
        begin, end = float(rest[1]), float(rest[2])
        p = Picture(area)
        p.ground(still)
        last = {}
        for frame in frames:
            if not begin <= frame["t"] <= end:
                continue
            for key, k in (("car", 3), ("person", 2)):
                for row in frame[key]:
                    here = (key, row[0])
                    at = p.at(row[k], row[k + 1])
                    if here in last and at != last[here]:
                        paint = PAINT[int(row[1])] if key == "car" else (250, 240, 120)
                        p.draw.line([last[here], at], fill=paint, width=3)
                    last[here] = at
        p.save(f"{name}_trails.png")
        return
    if rest and rest[0] == "strip":
        begin, gap, many = float(rest[1]), float(rest[2]), int(rest[3])
        across = min(many, 3)
        size = 620
        sheet = Image.new("RGB", (size * across, size * math.ceil(many / across)))
        for i in range(many):
            frame = min(frames, key=lambda f: abs(f["t"] - begin - i * gap))
            p = Picture(area, size)
            p.ground(still)
            p.moment(frame)
            sheet.paste(p.done(), (i % across * size, i // across * size))
        sheet.save(f"{name}_strip.png")
        print(f"{name}_strip.png")
        return
    for t in rest or ["30"]:
        frame = min(frames, key=lambda f: abs(f["t"] - float(t)))
        p = Picture(area)
        p.ground(still)
        p.moment(frame)
        p.save(f"{name}_{t}.png")


if __name__ == "__main__":
    main()
