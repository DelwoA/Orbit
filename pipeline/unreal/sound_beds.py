"""The long layers of a place: cut from field recordings where a good one is free, made here where not (all rain on roofs, and far traffic)."""
import numpy as np

from sound_tools import MODELS, RATE, band, calm, clean, cut, even, level, loop, read

BED = 32000                                # samples a second are enough for a layer
rng = np.random.default_rng(11)


def circular(x, answer):
    """Convolution that runs on from the end to the beginning."""
    n = len(x)
    return np.fft.irfft(np.fft.rfft(x, axis=0) * np.fft.rfft(answer, n, axis=0), n, axis=0)


def hiss(n, low, high, slope=0.5):
    """Stereo noise without a seam."""
    f = np.fft.rfftfreq(n, 1 / RATE)[:, None]
    s = rng.normal(size=(len(f), 2)) + 1j * rng.normal(size=(len(f), 2))
    s *= np.maximum(f, 20) ** -slope / (1 + (low / np.maximum(f, 1)) ** 4) / (1 + (f / high) ** 6)
    x = np.fft.irfft(s, n, axis=0)
    return x / x.std()


def drops(seconds, each_second, answer, kinds=24, spread=0.9):
    """Rain on something: `answer(k)` is what one drop of the k-th kind sounds like. Big drops are rare and loud."""
    n = int(seconds * RATE)
    out = np.zeros((n, 2))
    for k in range(kinds):
        hits = np.zeros((n, 2))
        count = rng.poisson(each_second * seconds / kinds)
        at = rng.integers(0, n, count)
        size = rng.pareto(2.6, count).clip(0, 9) + 0.12
        side = (rng.random(count) - 0.5) * spread + 0.5
        np.add.at(hits, (at, 0), size * np.sqrt(1 - side))
        np.add.at(hits, (at, 1), size * np.sqrt(side))
        one = answer(k)
        out += circular(hits, np.column_stack([one, one]))
    return out / out.std()


def ring(pitches, falls, strengths, seconds=0.25):
    t = np.arange(int(seconds * RATE)) / RATE
    x = sum(a * np.sin(2 * np.pi * f * t + rng.uniform(0, 6)) * np.exp(-t / d) for f, d, a in zip(pitches, falls, strengths))
    return x * np.minimum(1, t / 0.0003)


def splash(low, high, fall, seconds=0.05):
    t = np.arange(int(seconds * RATE)) / RATE
    x = band(rng.normal(size=(len(t) + 400, 1)), low, high, 2)[200:200 + len(t), 0]
    return x / np.abs(x).max() * np.exp(-t / fall) * np.minimum(1, t / 0.0004)


def tin(_):
    """A corrugated sheet on battens: many pitches, none a multiple of another, that ring for a moment."""
    f = rng.uniform(260, 520) * np.array([1, 1.71, 2.63, 3.9, 5.4, 7.7, 11.2]) * rng.uniform(0.94, 1.06, 7)
    return ring(f, 0.030 * (f[0] / f) ** 0.5 * rng.uniform(0.6, 1.5), (f[0] / f) ** 0.35 * rng.uniform(0.5, 1.5, 7)) + 0.5 * np.pad(splash(2500, 9000, 0.003), (0, int(0.25 * RATE) - int(0.05 * RATE)))


def asbestos(_):
    """Fibre cement is thick and dead: a dull knock."""
    f = rng.uniform(170, 420) * np.array([1, 1.9, 3.1, 4.7]) * rng.uniform(0.94, 1.06, 4)
    return ring(f, 0.011 * (f[0] / f) ** 0.4 * rng.uniform(0.7, 1.4), (f[0] / f) ** 0.8 * rng.uniform(0.5, 1.5, 4)) + 0.22 * np.pad(splash(1200, 5000, 0.004), (0, int(0.25 * RATE) - int(0.05 * RATE)))


def puddle(k):
    """On a wet road: a splash, and now and then the note of a bubble."""
    x = np.pad(splash(1800, 11000, rng.uniform(0.002, 0.007)), (0, int(0.05 * RATE)))
    if k % 4 == 0:
        t = np.arange(len(x)) / RATE
        f = rng.uniform(1100, 3800)
        x += 0.5 * np.sin(2 * np.pi * (f * t + f * 1.5 * t * t)) * np.exp(-t / 0.012) * np.minimum(1, t / 0.002)
    return x


def leaf(_):
    """A leaf gives way: soft, in the middle pitches. Banana and coconut leaves are the big slow ones."""
    low = rng.uniform(380, 1400)
    return splash(low, low * 5, rng.uniform(0.004, 0.012))


def sheet_of_car(_):
    f = rng.uniform(180, 380) * np.array([1, 1.6, 2.4, 3.7, 5.2]) * rng.uniform(0.95, 1.05, 5)
    return ring(f, 0.016 * (f[0] / f) ** 0.5 * rng.uniform(0.7, 1.3), (f[0] / f) ** 0.7)


def chorus(seconds, names, calls):
    """Birds of the neighbourhood, all far away: `calls` gives the cut calls, as sound.py made them."""
    n = int(seconds * RATE)
    out = np.zeros((n, 2))
    # What reaches one over gardens and walls: late, dull, and answered by every house.
    t = np.arange(int(1.1 * RATE)) / RATE
    space = band(rng.normal(size=(len(t), 2)), 300, 3500, 2) * np.exp(-t / 0.28)[:, None]
    space[:200] = 0
    space /= np.sqrt((space ** 2).sum(axis=0))
    for name, count in names:
        for _ in range(count):
            x = calls[name][rng.integers(len(calls[name]))]
            x = x / np.abs(x).max() * rng.uniform(0.2, 1)
            at, side = rng.integers(n), rng.uniform(0.15, 0.85)
            place = (at + np.arange(len(x))) % n
            np.add.at(out, place, x[:, :1] * np.array([[np.sqrt(1 - side), np.sqrt(side)]]))
    return band(out * 0.5 + circular(out, space), None, 4200, 1)


def make(register, calls):
    def save(name, x, of=(), rate=BED):
        x = level(x, -26)
        # A layer has no loud moments; what stands out is rounded.
        register.save("Bed" + name, 0.9 * np.tanh(x / 0.9), rate=rate, looping=True, group="Surroundings", of=of)

    town = band(cut("town", 34, 120), 70, 5200, 2)
    save("Town", loop(even(town, 2.0, 0.65), 5), ["town"])

    far = read(MODELS / "murmur.wav")[2 * RATE:, 0]
    half = len(far) // 2                   # two halves beside each other: left and right differ, as far traffic does
    far = band(np.column_stack([far[:half], far[half:2 * half]]), 45, 620, 2)
    save("Murmur", loop(even(far, 1.5, 0.5), 4), rate=16000)

    palms = band(cut("palms", 62, 150), 160, 9000, 2)
    save("Palms", loop(even(palms, 3, 0.4), 5), ["palms"])

    insects = clean(band(cut("paddy_evening", 250, 335), 3400, 13000), -14, 10, 1.0)
    insects = loop(even(insects, 1, 0.6), 5)
    save("Insects", insects, ["paddy_evening"])

    birds = [("Bulbul", 13), ("Tailorbird", 11), ("Robin", 8), ("Squirrel", 9), ("Crow", 12), ("Babbler", 5), ("Myna", 8), ("Barbet", 5), ("Koel", 3)]
    chirps = chorus(94, birds, calls)
    soft = loop(palms, 5)
    soft = np.tile(soft, (2, 1))[:len(chirps)]
    whole = level(chirps, -27) + level(soft, -40) + level(np.tile(insects, (2, 1))[:len(chirps)], -42)
    save("Garden", loop(whole, 6), ["palms", "paddy_evening", *(s for s in calls["sources"] if s.split("_")[0].title() in dict(birds))])

    night = clean(band(cut("paddy_night", 2, 62), 1150, 9000), -18, 10, 1.0)
    lonely = band(cut("paddy_frog", 108, 166), 1900, 12000)
    n = min(len(night), len(lonely))
    save("Crickets", loop(level(even(night[:n], 1, 0.8), -28) + level(even(lonely[:n], 1, 0.8), -29), 5), ["paddy_night", "paddy_frog"])

    save("Frogs", loop(even(band(cut("paddy_evening", 92, 184), 260, 11000), 2, 0.4), 5), ["paddy_evening"])
    save("Lake", loop(even(calm(band(cut("lake", 113, 172), 420, 9000)), 2, 0.6), 5), ["lake"])

    # The wet road from a recording of a yard, with single drops over it.
    yard = loop(even(band(cut("rain_yard", 30, 108), 220, 14000, 2), 3, 0.8), 5)
    n = len(yard)
    save("RainRoad", level(yard, -29) + level(drops(n / RATE, 900, puddle), -31) + level(hiss(n, 900, 9000, 0.35), -31), ["rain_yard"])
    seconds = 48
    n = seconds * RATE
    save("RainLeaves", level(drops(seconds, 1500, leaf), -27) + level(hiss(n, 700, 6000, 0.5), -33))
    save("RainTin", level(drops(seconds, 1100, tin), -26) + level(hiss(n, 500, 7000, 0.6), -36))
    save("RainAsbestos", level(drops(seconds, 1000, asbestos), -26) + level(hiss(n, 350, 4000, 0.8), -36))
    save("RainCar", level(band(drops(seconds, 420, sheet_of_car), None, 3800, 2), -26) + level(hiss(n, 150, 1500, 1.0), -36))

    # Under a ceiling: the roof above it, through boards, and a gutter outside the window.
    inside = band(np.roll(drops(seconds, 800, asbestos), 1000, axis=0), None, 1300, 1)
    gutter = drops(seconds, 60, lambda k: np.pad(ring([rng.uniform(500, 1500)], [0.02], [1], 0.2), (0, 0)))
    save("RainInside", level(inside, -27) + level(band(gutter, 300, 3000, 1), -38) + level(hiss(n, 200, 2500, 0.8), -37))


def thunder(register):
    """Claps from Singapore for the near ones, rolls from Taiwan for the far ones, all without the rain round them."""
    near = [(10, 17), (31.3, 39), (55, 62.5), (173.5, 181), (186, 194), (216.5, 225)]
    for i, (a, b) in enumerate(near):
        x = band(cut("rain_leaves", a, b), 28, 9000, 2)
        register.save(f"ThunderNear{i}", shaped(x), rate=BED, group="Surroundings", of=["rain_leaves"])
    for i, (name, a, b) in enumerate([("thunder_c", 4, 19), ("thunder_c", 93, 108), ("thunder_c", 167.5, 187), ("thunder_a", 426, 440)]):
        x = band(cut(name, a, b), 25, 900, 2)
        register.save(f"ThunderFar{i}", shaped(x), rate=16000, group="Surroundings", of=[name])


def shaped(x):
    x = clean(x, -20, 12, 1.3)
    n = len(x)
    x = x * np.minimum(1, np.arange(n) / (0.05 * RATE))[:, None] * np.minimum(1, (n - np.arange(n)) / (2.0 * RATE))[:, None]
    return np.tanh(x / np.abs(x).max() * 1.6) * 0.9


