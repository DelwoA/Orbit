"""Makes every sound file of the Unreal game, the list for the importer and the credits. Output: data/work/unreal/sound.

    unreal/sound_sources.py            fetches the recordings once (CC0 and CC BY only)
    unreal/sound.py                    makes everything, in about a minute
    unreal/sound.py calls hits         only some parts, to try something; then the list and the credits are not written

Engines, tyres, horns and the tune of the bread three-wheeler are not here: unreal/Source/OrbitCore/Private/Sound*.cpp makes them while one plays.
The murmur of far traffic and the generator are rendered with that same code: unreal/Tests/Core/test_sound_render.cpp says how.
"""
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import sound_beds                                                   # noqa: E402
import sound_calls                                                  # noqa: E402
import sound_hits                                                   # noqa: E402
import sound_music                                                  # noqa: E402
from sound_tools import MODELS, WAVES, Register, band, calm, level, loop, read   # noqa: E402

REPO = Path(__file__).resolve().parents[2]
PARTS = ("calls", "hits", "music", "places")


def part(name):
    register = Register()
    if name == "calls":
        sound_beds.make(register, sound_calls.make(register))
    elif name == "hits":
        sound_hits.make(register)
    elif name == "music":
        sound_music.make(register)
    elif name == "places":
        sound_beds.thunder(register)
        generator = level(band(read(MODELS / "generator.wav")[2 * 48000:], 60, 6000, 2), -20)
        register.save("Generator", 0.9 * np.tanh(loop(generator, 1.0) / 0.9), rate=24000, looping=True, group="Surroundings")
        a = loop(band(sound_beds.cut("playground", 2, 62), 380, 7000, 2), 4)
        b = loop(band(sound_beds.cut("school", 14, 64), 420, 7000, 2), 4)
        n = min(len(a), len(b))
        yard = sound_beds.even(calm(level(loop(a[:n], 3), -22) + level(loop(b[:n], 3), -26)), 1.0, 0.5).mean(axis=1, keepdims=True)
        register.save("School", 0.9 * np.tanh(yard / 0.9), rate=24000, looping=True, group="Surroundings", of=["playground", "school"])
    return register


def table(credits):
    """The table of docs/sound.md, between its two marks."""
    page = REPO / "docs" / "sound.md"
    if not page.exists():
        return
    rows = [f"| {c['title']} | {c['author']} | [{c['licence']}]({c['licence_address']}) | <{c['address']}> | {', '.join(c['used_for'])} |" for c in credits]
    head, _, rest = page.read_text().partition("<!-- credits -->\n")
    tail = rest.partition("<!-- end of credits -->")[2]
    page.write_text(head + "<!-- credits -->\n| Recording | Author | Licence | Address | Used for |\n|---|---|---|---|---|\n" + "\n".join(rows) + "\n<!-- end of credits -->" + tail)


if __name__ == "__main__":
    wanted = sys.argv[1:] or PARTS
    if unknown := set(wanted) - set(PARTS):
        sys.exit(f"unknown: {unknown}, there are {PARTS}")
    if not (MODELS / "murmur.wav").exists():
        sys.exit(f"{MODELS} is empty: see unreal/Tests/Core/test_sound_render.cpp")
    whole = Register()
    with ProcessPoolExecutor(2) as pool:
        for made in pool.map(part, wanted):
            whole.sounds |= made.sounds
            for source, names in made.used.items():
                whole.used.setdefault(source, []).extend(names)
    if set(wanted) == set(PARTS):
        table(whole.write(sound_hits.OWN_VOICES))
    size = sum((WAVES / f"{n}.wav").stat().st_size for n in whole.sounds)
    print(f"{len(whole.sounds)} sounds, {size / 1e6:.0f} MB")
