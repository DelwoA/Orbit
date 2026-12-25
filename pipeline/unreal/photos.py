"""Take the owner's own pictures into the project, with nobody recognisable in them.

Usage, from pipeline/:
    uv run --with onnxruntime python unreal/photos.py --fetch     (once: downloads the two detectors, both MIT)
    uv run --with onnxruntime python unreal/photos.py             (every new picture in data/photos/)

What happens to a picture, in this order: read into memory, turn upright, find faces and number plates, blur them, and only then write a copy without
any EXIF to data/work/unreal/photos/. The place, direction and day are kept in photos.json there. The originals in data/photos/ are never changed and never
committed. Everything runs on this computer. Without both detectors nothing is read at all.
A detector can miss a face, so look at every copy before you use it. See docs/storefronts.md.
"""
import argparse
import hashlib
import json
import math
import sys
import urllib.request
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter, ImageOps

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from config import ROOT, WORK, to_local

PHOTOS, OUT, MODELS = ROOT / "data" / "photos", WORK / "unreal" / "photos", WORK / "unreal" / "models"
DETECTORS = {
    "face_yunet.onnx": ("https://media.githubusercontent.com/media/opencv/opencv_zoo/main/models/face_detection_yunet/face_detection_yunet_2023mar.onnx",
                        "8f2383e4dd3cfbb4553ea8718107fc0423210dc964f9f4280604804ed2552fa4"),                     # MIT, Shiqi Yu
    "plate.onnx": ("https://github.com/ankandrew/open-image-models/releases/download/assets/yolo-v9-s-608-license-plates-end2end.onnx",
                   "2b878b38d9aa07b6ddc3ea75c4ffcb39869bc5c218e0a14002f60ab2f7b0be9a")}                         # MIT, ankandrew
KINDS = {".jpg", ".jpeg", ".png", ".tif", ".tiff", ".webp"}
FACE_SURE, PLATE_SURE = 0.45, 0.20                            # low on purpose: a blurred shop letter does no harm, a missed face does


class Refused(Exception):
    pass


def fetch(folder=MODELS):
    folder.mkdir(parents=True, exist_ok=True)
    for name, (url, digest) in DETECTORS.items():
        if (folder / name).exists() and hashlib.sha256((folder / name).read_bytes()).hexdigest() == digest:
            continue
        with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "map-tool/1.0"}), timeout=60) as r:
            data = r.read()
        if hashlib.sha256(data).hexdigest() != digest:
            raise Refused(f"{name} is not the file we checked, so it was not kept")
        (folder / name).write_bytes(data)
        print(f"{name}: {len(data) / 1e6:.1f} MB")


def load_detectors(folder=MODELS):
    """Both detectors, or an exception. There is no way to go on with only one."""
    for name, (_, digest) in DETECTORS.items():
        path = folder / name
        if not path.exists():
            raise Refused(f"{name} is missing, so no picture is read. Run photos.py --fetch first.")
        if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise Refused(f"{name} is damaged or changed, so no picture is read. Delete it and run photos.py --fetch.")
    try:
        import onnxruntime
    except ImportError:
        raise Refused("onnxruntime is missing, so no picture is read. Start with: uv run --with onnxruntime python unreal/photos.py") from None
    options = onnxruntime.SessionOptions()
    options.intra_op_num_threads = 2
    return {name: onnxruntime.InferenceSession(str(folder / name), options, providers=["CPUExecutionProvider"]) for name in DETECTORS}


def tiles(pic, side):
    """The whole picture small, then overlapping parts at up to 2,560 dots wide, so that people far away are found too. Yields (square, scale, x, y)."""
    for longest in (side, 2560):
        k = longest / max(pic.size)
        if k > 1 and longest > side:
            k = 1.0
        small = pic.resize((max(1, round(pic.width * k)), max(1, round(pic.height * k))), Image.LANCZOS)
        if longest > side and max(small.size) <= side:
            return
        step = side * 3 // 4
        for y in range(0, max(small.height - side, 0) + step, step):
            for x in range(0, max(small.width - side, 0) + step, step):
                x0, y0 = max(min(x, small.width - side), 0), max(min(y, small.height - side), 0)
                square = Image.new("RGB", (side, side), (114, 114, 114))
                square.paste(small.crop((x0, y0, min(x0 + side, small.width), min(y0 + side, small.height))), (0, 0))
                yield square, k, x0, y0


def find_faces(session, pic):
    out = []
    names = [o.name for o in session.get_outputs()]
    for square, k, x0, y0 in tiles(pic, 640):
        a = np.asarray(square, np.float32)[..., ::-1].transpose(2, 0, 1)[None]
        got = dict(zip(names, session.run(None, {session.get_inputs()[0].name: np.ascontiguousarray(a)})))
        for stride in (8, 16, 32):
            n = 640 // stride
            score = np.sqrt(np.clip(got[f"cls_{stride}"].reshape(-1), 0, 1) * np.clip(got[f"obj_{stride}"].reshape(-1), 0, 1))
            box = got[f"bbox_{stride}"].reshape(-1, 4)
            for i in np.flatnonzero(score > FACE_SURE):
                cx, cy = (i % n + box[i, 0]) * stride, (i // n + box[i, 1]) * stride
                w, h = math.exp(box[i, 2]) * stride, math.exp(box[i, 3]) * stride
                out.append(((cx - w / 2 + x0) / k, (cy - h / 2 + y0) / k, (cx + w / 2 + x0) / k, (cy + h / 2 + y0) / k))
    return out


def find_plates(session, pic):
    out = []
    for square, k, x0, y0 in tiles(pic, 608):
        a = np.asarray(square, np.float32).transpose(2, 0, 1)[None] / 255
        for row in session.run(None, {session.get_inputs()[0].name: a})[0].reshape(-1, 7):
            if row[6] > PLATE_SURE:
                out.append(tuple(float(v) for v in ((row[1] + x0) / k, (row[2] + y0) / k, (row[3] + x0) / k, (row[4] + y0) / k)))
    return out


def merge(boxes):
    """One box for finds that overlap."""
    out = []
    for b in sorted(boxes):
        joined = True
        while joined:
            joined = False
            for c in out:
                if b[0] < c[2] and c[0] < b[2] and b[1] < c[3] and c[1] < b[3]:
                    out.remove(c)
                    b, joined = (min(b[0], c[0]), min(b[1], c[1]), max(b[2], c[2]), max(b[3], c[3])), True
                    break
        out.append(b)
    return out


def blur(pic, boxes):
    """Average each find to at most five cells across, then soften the cells. What was there cannot be worked out again."""
    pic = pic.copy()
    for x0, y0, x1, y1 in boxes:
        mx, my = (x1 - x0) * 0.25 + 2, (y1 - y0) * 0.25 + 2
        box = (max(int(x0 - mx), 0), max(int(y0 - my), 0), min(int(x1 + mx) + 1, pic.width), min(int(y1 + my) + 1, pic.height))
        w, h = box[2] - box[0], box[3] - box[1]
        if w < 1 or h < 1:
            continue
        k = 5 / max(w, h)
        cells = pic.crop(box).resize((max(1, round(w * k)), max(1, round(h * k))), Image.BOX).resize((w, h), Image.BILINEAR)
        pic.paste(cells.filter(ImageFilter.GaussianBlur(max(w, h) / 12)), box[:2])
    return pic


def degrees(value, ref):
    d, m, s = (float(v) for v in value)
    return (d + m / 60 + s / 3600) * (-1 if ref in ("S", "W") else 1)


def read_exif(pic):
    """The few facts we keep: place, direction, day and angle of view. Camera, owner, serial number and all else are dropped."""
    exif = pic.getexif()
    gps, more, out = exif.get_ifd(0x8825), exif.get_ifd(0x8769), {}
    try:
        lat, lon = degrees(gps[2], gps[1]), degrees(gps[4], gps[3])
        if abs(lat) <= 90 and abs(lon) <= 180 and (lat, lon) != (0, 0):
            out["lat"], out["lon"] = round(lat, 7), round(lon, 7)
    except (KeyError, TypeError, ValueError, ZeroDivisionError):
        pass
    try:
        way = float(gps[17])
        if 0 <= way <= 360:
            out["direction"] = round((way + (-2.0 if gps.get(16) == "M" else 0)) % 360, 1)      # the compass points about 2 degrees west of north here
    except (KeyError, TypeError, ValueError, ZeroDivisionError):
        pass
    taken = str(more.get(0x9003, ""))
    if len(taken) >= 10 and taken[:4].isdigit():
        out["day"] = taken[:10].replace(":", "-")
    if more.get(0xA405):
        turned = exif.get(0x0112, 1) >= 5
        across = 24 if turned or pic.height > pic.width else 36
        out["view"] = round(math.degrees(2 * math.atan(across / 2 / float(more[0xA405]))), 1)
    return out


def match(facts, fronts):
    """The shop front in the picture: near, within the view, and with its face to the camera. Returns (id, metres, sure) or None."""
    if "lat" not in facts:
        return None
    x, z = (float(v) for v in to_local(facts["lon"], facts["lat"]))
    way = math.radians(facts["direction"]) if "direction" in facts else None
    best = []
    for key, f in fronts.items():
        dx, dz = f["at"][0] - x, f["at"][1] - z
        far = math.hypot(dx, dz)
        if not 1 < far < (45 if way is not None else 25) or (-dx * f["facing"][0] - dz * f["facing"][1]) / far < 0.25:
            continue
        off = 0.0
        if way is not None:
            off = abs((math.atan2(dx, -dz) - way + math.pi) % (2 * math.pi) - math.pi)
            if off > math.radians(facts.get("view", 65) / 2):
                continue
        best.append((far * (1 + 4 * off), key, far))
    if not best:
        return None
    best.sort()
    clear = len(best) == 1 or best[1][0] > best[0][0] * 1.5
    return best[0][1], round(best[0][2], 1), way is not None and clear


def take(path, detectors, fronts, out=OUT):
    """One picture. Nothing is written before the blur."""
    raw = path.read_bytes()
    key = hashlib.sha256(raw).hexdigest()[:12]
    with Image.open(path) as opened:
        facts = read_exif(opened)
        pic = ImageOps.exif_transpose(opened).convert("RGB")
    faces, plates = merge(find_faces(detectors["face_yunet.onnx"], pic)), merge(find_plates(detectors["plate.onnx"], pic))
    clean = Image.fromarray(np.asarray(blur(pic, faces + plates)))      # a new image: it carries no EXIF, no thumbnail and no profile
    out.mkdir(parents=True, exist_ok=True)
    clean.save(out / f"{key}.jpg", quality=95, subsampling=0)
    found = match(facts, fronts)
    entry = dict(file=f"data/work/unreal/photos/{key}.jpg", size=list(clean.size), blurred=dict(faces=len(faces), plates=len(plates)), checked=False, **facts)
    if found:
        entry.update(storefront=found[0], building=found[0].rsplit("-", 1)[0], metres=found[1], sure=found[2])
    return key, entry


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--fetch", action="store_true", help="download the detectors")
    a = p.parse_args()
    if a.fetch:
        return fetch()
    detectors = load_detectors()                               # first of all, so that nothing is read without them
    if not PHOTOS.exists():
        raise Refused(f"there is no folder {PHOTOS}. Make it and put your own pictures in it.")
    fronts = json.loads((WORK / "unreal" / "signs" / "storefronts.json").read_text())["storefronts"]
    listing = OUT / "photos.json"
    known = json.loads(listing.read_text()) if listing.exists() else {}
    done = 0
    for path in sorted(PHOTOS.rglob("*")):
        if path.is_dir() or path.name.startswith("."):
            continue
        if path.suffix.lower() not in KINDS:
            print(f"{path.name}: left out. Export HEIC or RAW pictures as JPEG with their location first; videos are not read.")
            continue
        if hashlib.sha256(path.read_bytes()).hexdigest()[:12] in known:
            continue
        key, entry = take(path, detectors, fronts)
        known[key] = entry
        listing.write_text(json.dumps(known, indent=1))
        done += 1
        print(f"{path.name} -> {key}: {entry['blurred']['faces']} faces, {entry['blurred']['plates']} plates, shop {entry.get('storefront', 'not found')}{'' if entry.get('sure') else ' (please check)'}")
    print(f"{done} new pictures, {len(known)} in all. Look at each one before you use it.")


if __name__ == "__main__":
    try:
        main()
    except Refused as why:
        sys.exit(f"Stopped: {why}")
