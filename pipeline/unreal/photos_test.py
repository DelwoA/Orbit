"""Tests of photos.py, with pictures made here and one public domain NASA portrait. Run: uv run --with onnxruntime python unreal/photos_test.py"""
import io
import math
import sys
import tempfile
import unittest
import urllib.request
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import photos
import sign_extras
from config import WORK, to_lonlat

PORTRAIT = WORK / "unreal" / "photos_test" / "astronaut.png"      # NASA portrait of Eileen Collins, public domain, only for this test


def portrait():
    if not PORTRAIT.exists():
        PORTRAIT.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen("https://raw.githubusercontent.com/scikit-image/scikit-image/v0.22.0/skimage/data/astronaut.png", timeout=30) as r:
            PORTRAIT.write_bytes(r.read())
    return Image.open(PORTRAIT).convert("RGB")


def jpeg(path, pic, lat=None, lon=None, way=None, ref="T", turn=1):
    exif = Image.Exif()
    exif[0x010F], exif[0x0110], exif[0x013B], exif[0x0112] = "MakerName", "ModelName", "Owner Name", turn
    exif.get_ifd(0x8769).update({0x9003: "2026:12:24 09:30:00", 0xA405: 26, 0xA431: "SERIAL123"})
    if lat is not None:
        split = lambda v: (int(v), int(v * 60 % 60), v * 3600 % 60)
        exif.get_ifd(0x8825).update({1: "N", 2: split(lat), 3: "E", 4: split(lon)})
    if way is not None:
        exif.get_ifd(0x8825).update({16: ref, 17: way})
    pic.save(path, exif=exif, quality=95)


def detail(pic, box):
    a = np.asarray(pic.crop(box).convert("L"), np.float32)
    return float(np.abs(np.diff(a, axis=1)).mean())


class Refusing(unittest.TestCase):
    def test_no_detector_means_nothing_is_read(self):
        with tempfile.TemporaryDirectory() as d, self.assertRaisesRegex(photos.Refused, "missing"):
            photos.load_detectors(Path(d))

    def test_a_changed_detector_is_not_trusted(self):
        with tempfile.TemporaryDirectory() as d:
            for name in photos.DETECTORS:
                (Path(d) / name).write_bytes(b"not the model")
            with self.assertRaisesRegex(photos.Refused, "damaged"):
                photos.load_detectors(Path(d))


class Taking(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.detectors = photos.load_detectors()

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.dir = Path(self.folder.name)
        self.addCleanup(self.folder.cleanup)

    def test_face_and_plate_are_blurred_and_the_rest_is_kept(self):
        """Would catch wrong decoding of either model, or a blur in the wrong place when the picture is large."""
        scene = Image.new("RGB", (3000, 2000), (120, 125, 120))
        face = portrait()
        scene.paste(face, (300, 700))
        plate = Image.fromarray(sign_extras.plate(3, False, False, 0.52, 0.11, 700)["color"])
        car = Image.new("RGB", (900, 420), (40, 50, 90))
        car.paste(plate, (270, 280))
        scene.paste(car, (1800, 1200))
        jpeg(self.dir / "a.jpg", scene)
        key, entry = photos.take(self.dir / "a.jpg", self.detectors, {}, self.dir / "out")
        clean = Image.open(self.dir / "out" / f"{key}.jpg")
        self.assertEqual(clean.size, scene.size)
        self.assertGreaterEqual(entry["blurred"]["faces"], 1)
        self.assertGreaterEqual(entry["blurred"]["plates"], 1)
        eyes, digits, badge = (300 + 180, 700 + 80, 300 + 260, 700 + 180), (2100, 1490, 2400, 1545), (300 + 20, 700 + 380, 300 + 180, 700 + 500)
        self.assertLess(detail(clean, eyes), detail(scene, eyes) * 0.35)
        self.assertLess(detail(clean, digits), detail(scene, digits) * 0.35)
        self.assertGreater(detail(clean, badge), detail(scene, badge) * 0.8)

    def test_nothing_personal_is_left_in_the_file(self):
        jpeg(self.dir / "b.jpg", Image.new("RGB", (640, 480), "grey"), 6.8, 79.92, 90)
        key, _ = photos.take(self.dir / "b.jpg", self.detectors, {}, self.dir / "out")
        data = (self.dir / "out" / f"{key}.jpg").read_bytes()
        self.assertEqual(len(Image.open(io.BytesIO(data)).getexif()), 0)
        for word in (b"Exif", b"Owner Name", b"SERIAL123", b"MakerName"):
            self.assertNotIn(word, data)

    def test_a_turned_picture_is_stood_up_before_the_search(self):
        """Phones store portrait pictures on their side; a face on its side is easily missed."""
        jpeg(self.dir / "c.jpg", portrait().rotate(90, expand=True).resize((500, 512)), turn=6)
        _, entry = photos.take(self.dir / "c.jpg", self.detectors, {}, self.dir / "out")
        self.assertEqual(entry["size"], [512, 500])
        self.assertGreaterEqual(entry["blurred"]["faces"], 1)


class Matching(unittest.TestCase):
    def setUp(self):                                           # the camera stands at (0, 0); x is east, z is south
        lon, lat = to_lonlat(0.0, 0.0)
        self.here = dict(lat=float(lat), lon=float(lon), view=65)
        self.fronts = {"aaaa0000-0": dict(at=[0, -12], facing=[0, 1]), "bbbb0000-0": dict(at=[12, 0], facing=[-1, 0]), "cccc0000-0": dict(at=[0, -8], facing=[0, -1])}

    def test_the_direction_picks_the_shop(self):
        """Would catch east and west, or north and south, the wrong way round. The nearer building to the north shows its back."""
        self.assertEqual(photos.match(self.here | dict(direction=0), self.fronts)[0], "aaaa0000-0")
        self.assertEqual(photos.match(self.here | dict(direction=90), self.fronts)[0], "bbbb0000-0")
        self.assertIsNone(photos.match(self.here | dict(direction=200), self.fronts))

    def test_without_direction_or_place_it_does_not_pretend(self):
        self.assertFalse(photos.match(self.here, self.fronts)[2])
        self.assertIsNone(photos.match({}, self.fronts))

    def test_exif_place_is_read_back(self):
        with tempfile.TemporaryDirectory() as d:
            jpeg(Path(d) / "x.jpg", Image.new("RGB", (400, 300)), 6.8013784, 79.9229672, 182.0, "M")
            facts = photos.read_exif(Image.open(Path(d) / "x.jpg"))
        self.assertAlmostEqual(facts["lat"], 6.8013784, 5)
        self.assertAlmostEqual(facts["lon"], 79.9229672, 5)
        self.assertEqual((facts["direction"], facts["day"]), (180.0, "2026-12-24"))
        self.assertAlmostEqual(facts["view"], math.degrees(2 * math.atan(18 / 26)), 0)

    def test_a_picture_without_gps(self):
        self.assertEqual(photos.read_exif(Image.new("RGB", (10, 10))), {})


if __name__ == "__main__":
    unittest.main()
