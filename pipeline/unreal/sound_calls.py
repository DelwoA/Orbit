"""Animals, each cut out of its recording and freed from what is behind it."""
import numpy as np

import sound_sources as sources
from sound_tools import RATE, band, bursts, clean, cut, edges, peak

# Which recordings, the pitches the animal uses, the shortest and the longest call or series, and how many to keep.
# Shorter bursts are bits of a call, or something else: the pictures of all of them were looked at.
KINDS = {
    "Crow": (["crow_a", "crow_b", "crow_c", "crow_d", "crow_e"], 450, 6500, 1.0, 4.0, 6),
    "Koel": (["koel_a", "koel_b", "koel_c", "koel_d"], 450, 3800, 1.0, 8.0, 4),
    "Squirrel": (["squirrel_a", "squirrel_b", "squirrel_c"], 2500, 14000, 1.0, 7.0, 4),
    "Bulbul": (["bulbul_a", "bulbul_b", "bulbul_c"], 1000, 7000, 0.8, 3.0, 5),
    "Robin": (["robin_a", "robin_b", "robin_c"], 1500, 9500, 0.9, 4.0, 5),
    "Myna": (["myna_a", "myna_b"], 800, 9000, 1.0, 5.0, 4),
    "Barbet": (["barbet_a", "barbet_b", "barbet_c"], 500, 2600, 1.2, 9.0, 4),
    "Lapwing": (["lapwing_a", "lapwing_b"], 1200, 9000, 0.7, 4.0, 4),
    "Babbler": (["babbler_a", "babbler_b"], 1500, 9500, 1.0, 5.0, 4),
    "Coucal": (["coucal_a", "coucal_b"], 180, 1300, 1.2, 8.0, 3),
    "Kingfisher": (["kingfisher_a", "kingfisher_b"], 1500, 9000, 0.6, 5.0, 4),
    "Tailorbird": (["tailorbird_a", "tailorbird_b"], 1800, 10000, 0.35, 5.0, 4),
    "Dog": (["dogs", "dog_a", "dog_b", "dog_c"], 280, 7000, 1.0, 6.0, 6),
    "Rooster": (["rooster_a", "rooster_b"], 380, 7000, 1.5, 3.5, 4),
    "Gecko": (["gecko_a"], 900, 9000, 0.12, 3.0, 4),
    "Toad": (["toad_a", "toad_b"], 450, 3500, 1.0, 7.0, 4),
    "Frog": (["frog_a", "frog_b", "frog_c", "frog_d"], 300, 6000, 1.5, 4.0, 5),
}

# Numbers of what the search found but is not that animal, is the same call twice, or drowns in noise.
WRONG = {"Crow": (2, 4), "Koel": (3,), "Squirrel": (2,), "Bulbul": (1, 2, 4), "Myna": (1, 2), "Barbet": (0, 2, 3), "Lapwing": (2,), "Coucal": (1, 2), "Kingfisher": (3,), "Tailorbird": (1,), "Dog": (2,), "Frog": (2, 4), "Gecko": (1, 2, 3)}


def make(register):
    """Saves Call<Kind><number> and returns the calls by kind, and under "sources" the recordings that were used."""
    made = {"sources": []}
    for kind, (names, low, high, least, most, keep) in KINDS.items():
        found = []
        for name in names:
            x = band(cut(name).mean(axis=1, keepdims=True), low, high)
            x = clean(x, -30, 30, 2.2)
            # From each recording at most its share, so that not one animal says everything.
            share = int(np.ceil(keep / len(names))) + 1
            for rank, (a, b, clear) in enumerate(bursts(x, gap=1.0 if kind == "Barbet" else 0.7, least=least, most=most)[:share]):
                a, b = max(0, a - int(0.03 * RATE)), min(len(x), b + int(0.12 * RATE))
                found.append((rank, -clear, name, x[a:b]))
        found.sort(key=lambda f: f[:2])
        made[kind] = []
        good = [f for n, f in enumerate(found[:keep]) if n not in WRONG.get(kind, ())]
        for i, (_, _, name, x) in enumerate(good):
            x = peak(edges(x, 0.008, 0.10), -3)
            register.save(f"Call{kind}{i}", x, rate=32000, group="Surroundings", of=[name])
            made[kind].append(x)
            if name not in made["sources"]:
                made["sources"].append(name)
        print(f"{kind}: {len(made[kind])} calls, " + ", ".join(f"{len(x) / RATE:.1f} s" for x in made[kind]), flush=True)
        if not made[kind]:
            raise ValueError(f"nothing calls in the recordings of {kind}")
    # Two or three barks at a time, for a dog that one sees.
    x = clean(band(cut("dogs").mean(axis=1, keepdims=True), 280, 7000), -30, 30, 2.2)
    for i, (a, b, _) in enumerate(bursts(x, gap=0.05, least=0.12, most=0.6)[:5]):
        register.save(f"Bark{i}", peak(edges(x[max(0, a - int(0.02 * RATE)):b + int(0.10 * RATE)], 0.008, 0.08), -3), rate=32000, group="Surroundings", of=["dogs"])
    return made


assert all(n in sources.ANIMALS or n in sources.FIELD for names, *_ in KINDS.values() for n in names)
