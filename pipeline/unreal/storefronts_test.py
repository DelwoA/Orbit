"""Tests of storefronts.py. They read the made files, so run storefronts.py first. Run: uv run python unreal/storefronts_test.py"""
import copy
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import storefronts as sf

MADE = json.loads((sf.OUT / "storefronts.json").read_text())["storefronts"]
SLOTS = json.loads((sf.OUT / "chunks.json").read_text())
KEY = next(k for k, f in MADE.items() if "source" not in f and "vacant" not in f)


def lines(front):
    return [line["text"] for line in front["board"]["lines"]] + [front["board"].get("phone", "")]


class Made(unittest.TestCase):
    def test_every_unit_of_the_map_has_its_own_entry(self):
        """If a list is one too long or too short, every shop after it carries the board of another."""
        keys = [k for square in SLOTS.values() for k in square]
        self.assertEqual(len(keys), len(set(keys)))
        self.assertEqual(set(keys), set(MADE))
        for f in sorted((sf.WORLD / "chunks").glob("*.bin"))[::7]:
            self.assertEqual(len(sf.read_chunk(f).get("signs", [])), len(SLOTS.get(f.stem, [])), f.stem)

    def test_the_same_map_gives_the_same_shops(self):
        """A shop that changes its name between two runs would lose its override and its place in a player's memory."""
        fronts, slots = sf.keep_on_the_map(*sf.build(sf.load_buildings()))
        self.assertEqual(slots, SLOTS)
        plain = {k: f for k, f in json.loads(json.dumps(fronts)).items() if not MADE[k]["replaced"]}
        self.assertEqual(plain, {k: MADE[k] for k in plain})

    def test_no_invented_shop_has_the_name_of_a_real_one(self):
        real = {sf.plain(s["full"]) for s in sf.raw_places().values()}
        for k, f in MADE.items():
            if "source" not in f and "vacant" not in f and not f["replaced"]:
                self.assertNotIn(sf.plain(f["name"]["en"]), real, k)

    def test_classes_say_what_is_real(self):
        for k, f in MADE.items():
            self.assertEqual(f["class"]["name"], "B" if "source" in f else "D", k)
            self.assertEqual(f["class"]["look"], "D", k)

    def test_telephone_numbers_cannot_be_real(self):
        """073 and 079 were never given to an operator, and no Colombo number starts with 0. A real shop never gets a number at all."""
        for k, f in MADE.items():
            number = re.sub(r"\D", "", f["board"].get("phone", ""))
            if number:
                self.assertRegex(number, r"^(073\d{7}|079\d{7}|0110\d{6})$", k)
                self.assertNotIn("source", f, k)

    def test_private_people_and_junk_are_not_shown(self):
        for name in ("Nalina Gunarathna", "Dr. Somebody Perera", "Accounting with Harinda Gajasinghe"):
            self.assertTrue(sf.is_person(name), name)
        for name in ("Perera Stores", "Silva Hardware", "Fernando", "Sampath Bank", "New Mendis Bakers"):
            self.assertFalse(sf.is_person(name), name)

    def test_sinhala_keeps_its_joiners(self):
        """Without U+200D after the hal sign, words such as ශ්‍රී fall apart on the board."""
        for k, f in MADE.items():
            for text in lines(f):
                self.assertNotRegex(text, "ශ්රී|ප්ර|ක්ර|බ්ර|ද්ය", f"{k} {text}")

    def test_boards_fit_their_shop(self):
        for k, f in MADE.items():
            self.assertLessEqual(f["board"]["w"], f["width"] + 0.3, k)
            self.assertTrue(0.3 <= f["board"]["h"] <= 2 and f["board"]["lines"], k)


class Overrides(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.dir, self.fronts = Path(folder.name), {KEY: copy.deepcopy(MADE[KEY])}

    def write(self, change, key=KEY):
        (self.dir / f"{key}.json").write_text(json.dumps(change))

    def test_only_the_named_fields_change(self):
        self.write({"name": {"en": "My Own Shop"}, "board": {"colours": {"back": "#112233"}}})
        self.assertEqual(sf.apply_overrides(self.fronts, self.dir), [KEY])
        f = self.fronts[KEY]
        self.assertEqual((f["name"]["en"], f["name"]["si"]), ("My Own Shop", MADE[KEY]["name"]["si"]))
        self.assertEqual((f["board"]["colours"]["back"], f["board"]["colours"]["letters"]), ("#112233", MADE[KEY]["board"]["colours"]["letters"]))
        self.assertEqual(f["replaced"], f"{KEY}.json")

    def test_mistakes_are_said_and_not_swallowed(self):
        for change, key, word in (({}, "00000000-0", "no storefront"), ({"bord": {}}, KEY, "unknown field bord"), ({"board": {"colour": "red"}}, KEY, "unknown field board.colour"),
                                  ({"board": {"picture": "data/work/unreal/photos/none.jpg"}}, KEY, "not there"), ({"board": {"picture": "data/photos/a.jpg"}}, KEY, "blurred copy")):
            for f in self.dir.glob("*"):
                f.unlink()
            self.write(change, key)
            with self.assertRaisesRegex(ValueError, word):
                sf.apply_overrides(copy.deepcopy(self.fronts), self.dir)


if __name__ == "__main__":
    unittest.main()
