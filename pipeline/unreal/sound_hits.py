"""Short sounds made here: steps, doors, crashes, breath, water, cloth, bells. Voices and blows come from CC0 recordings."""
import numpy as np
from scipy import signal

from config import GAME
from sound_tools import RATE, band, edges, peak, read

rng = np.random.default_rng(23)


def time(seconds):
    return np.arange(int(seconds * RATE)) / RATE


def rush(seconds, low, high, order=2):
    n = int(seconds * RATE)
    x = band(rng.normal(size=(n + 4000, 1)), low, high, order)[2000:2000 + n, 0]
    return x / x.std() * 0.25


def bump(pitch, fall, seconds=0.25, bend=0.35):
    """Something heavy and soft: a low note that sinks while it dies."""
    t = time(seconds)
    f = pitch * (1 + bend * np.exp(-t / 0.012))
    return np.sin(2 * np.pi * np.cumsum(f) / RATE) * np.exp(-t / fall) * np.minimum(1, t / 0.0015)


def modes(pitches, falls, strengths, seconds):
    t = time(seconds)
    return sum(a * np.sin(2 * np.pi * f * t + rng.uniform(0, 6)) * np.exp(-t / d) for f, d, a in zip(pitches, falls, strengths)) * np.minimum(1, t / 0.0004)


def lay(seconds, *parts):
    """Puts sounds on a line: (start in seconds, strength, sound)."""
    out = np.zeros(int(seconds * RATE))
    for at, much, x in parts:
        i = int(at * RATE)
        n = min(len(x), len(out) - i)
        out[i:i + n] += much * x[:n]
    return out


def grains(seconds, count, low, high, spread, fall=0.0025):
    """Loose stones and dry leaves: many small cracks, thick at first."""
    out = np.zeros(int(seconds * RATE))
    for _ in range(count):
        at = min(rng.gamma(1.6, spread), seconds - 0.02)
        k = time(0.015)
        f = np.exp(rng.uniform(np.log(low), np.log(high)))
        one = np.sin(2 * np.pi * f * k + rng.uniform(0, 6)) * np.exp(-k / (fall * rng.uniform(0.5, 2))) + 0.4 * rng.normal(size=len(k)) * np.exp(-k / 0.001)
        i = int(at * RATE)
        out[i:i + len(k)] += one[:len(out) - i] * min(rng.pareto(2.2), 3) * 0.4
    return np.tanh(out)


def slap(at, much):
    """A rubber slipper that catches up with the heel."""
    return (at, much, rush(0.03, 900, 5200) * np.exp(-time(0.03) / 0.005) * 3)


def step(ground):
    heel, late = rng.uniform(0.8, 1.1), rng.uniform(0.055, 0.085)
    low = bump(rng.uniform(85, 125), 0.022)
    if ground in ("Asphalt", "Concrete"):
        bright = 1.35 if ground == "Concrete" else 1.0
        scuff = rush(0.09, 1200, 6500 * bright) * np.exp(-((time(0.09) - 0.035) / 0.02) ** 2)
        return lay(0.28, (0, 0.55 * heel, low), (0, 0.5 * bright, rush(0.03, 500, 3800 * bright) * np.exp(-time(0.03) / 0.006) * 3), (0.02, 0.35, scuff), slap(late, 0.55 * bright))
    if ground == "Gravel":
        return lay(0.34, (0, 0.4, low), (0, 1.0, grains(0.30, 90, 1500, 8000, 0.045)), (0.09, 0.5, grains(0.2, 40, 1200, 6000, 0.03)))
    if ground == "Laterite":
        return lay(0.3, (0, 0.7, low), (0, 0.5, grains(0.24, 34, 900, 5000, 0.035)), (0, 0.5, rush(0.12, 250, 1800) * np.exp(-time(0.12) / 0.025) * 1.5), slap(late, 0.2))
    if ground == "Grass":
        t = time(0.24)
        return lay(0.32, (0, 0.45, bump(75, 0.03)), (0, 0.8, rush(0.24, 1800, 9000) * np.exp(-((t - 0.06) / 0.05) ** 2)), (0.03, 0.35, grains(0.2, 16, 1500, 6000, 0.05)))
    if ground == "Mud":
        t = time(0.22)
        x = rush(0.22, 200, 2600)
        # The foot comes out again: a small hole that opens and shuts.
        pull = np.sin(2 * np.pi * np.cumsum(260 + 700 * t / 0.22) / RATE) * np.exp(-((t - 0.15) / 0.03) ** 2)
        return lay(0.34, (0, 0.6, bump(70, 0.035)), (0, 1.0, x * np.exp(-t / 0.05)), (0.05, 0.25, pull), (0.12, 0.3, grains(0.15, 14, 500, 2200, 0.03, 0.005)))
    if ground == "Metal":
        f = rng.uniform(210, 300) * np.array([1, 1.63, 2.71, 4.1, 6.3])
        return lay(0.5, (0, 0.6, low), (0, 0.45, modes(f, [0.12, 0.09, 0.06, 0.04, 0.03], [1, 0.8, 0.6, 0.4, 0.3], 0.45)), slap(late, 0.35))
    raise ValueError(ground)


def water(seconds, size):
    """A splash: the hole, the drops that fly up, and bubbles that close behind it."""
    t = time(seconds)
    x = rush(seconds, 350, 6500) * np.minimum(1, t / 0.01) * np.exp(-t / (0.10 + 0.22 * size)) * 1.4
    x += size * lay(seconds, (0, 1, bump(60, 0.06, min(seconds, 0.4))))
    for _ in range(int(10 + 34 * size)):
        at = min(rng.gamma(2, 0.07 + 0.07 * size), seconds - 0.05)
        k = time(0.045)
        f = rng.uniform(380, 2100)
        x += lay(seconds, (at, 0.25 * rng.random(), np.sin(2 * np.pi * (f * k + f * 3 * k * k)) * np.exp(-k / 0.011) * np.minimum(1, k / 0.002)))
    return x


def breath(out):
    """Air through a throat and an open mouth."""
    seconds = rng.uniform(0.50, 0.62) if out else rng.uniform(0.40, 0.5)
    t = time(seconds)
    shape = np.sin(np.pi * (t / seconds) ** (0.6 if out else 1.3)) ** 1.5
    tract = [(620, 5, 1.0), (1350, 6, 0.7), (2700, 6, 0.4)] if out else [(900, 4, 0.5), (1900, 5, 0.8), (3300, 5, 0.6)]
    raw = rng.normal(size=len(t))
    x = sum(g * signal.lfilter(*signal.iirpeak(f * rng.uniform(0.95, 1.05), q, fs=RATE), raw) for f, q, g in tract)
    return x * shape


def glass(seconds, count, spread):
    x = np.zeros(int(seconds * RATE))
    for _ in range(count):
        f = rng.uniform(2200, 9000)
        x += lay(seconds, (min(rng.gamma(1.5, spread), seconds - 0.2), min(rng.pareto(2.5), 2) * 0.35, modes([f, f * 1.62, f * 2.3], [0.05, 0.03, 0.02], [1, 0.5, 0.3], 0.18)))
    return x


def crash(size):
    seconds = 0.9 + 1.1 * size
    t = time(seconds)
    f = rng.uniform(85, 130) * np.array([1, 1.7, 2.4, 3.6, 5.1, 7.3, 9.6, 13.0]) * rng.uniform(0.94, 1.06, 8)
    body = modes(f, 0.05 + 0.16 * size * (f[0] / f) ** 0.5, (f[0] / f) ** 0.35, seconds)
    crumple = rush(seconds, 250, 5500) * np.exp(-t / (0.05 + 0.11 * size)) * (0.6 + 0.4 * np.abs(np.sin(2 * np.pi * 31 * t + rng.uniform(0, 3)))) * 2.2
    x = 0.5 * body + crumple + lay(seconds, (0, 1.2, bump(58, 0.09, 0.5)))
    if size > 0.5:
        x += 0.5 * lay(seconds, (0.03, 1, glass(seconds - 0.05, 60, 0.16)))
    # Parts fall down.
    for _ in range(int(1 + 5 * size)):
        g = rng.uniform(400, 1500)
        x += lay(seconds, (rng.uniform(0.25, max(0.3, seconds - 0.35)), 0.10, modes([g, g * 1.7, g * 2.9], [0.05, 0.04, 0.02], [1, 0.6, 0.5], 0.25)))
    return np.tanh(1.4 * x)


def door(kind, shuts):
    click = lambda pitch: modes([pitch, pitch * 1.9, pitch * 3.3], [0.012, 0.008, 0.005], [1, 0.8, 0.6], 0.06) + np.pad(rush(0.01, 1500, 8000) * 1.5, (0, int(0.06 * RATE) - int(0.01 * RATE)))
    if kind == "Bus":                       # folding doors, moved by air
        t = time(0.9)
        air = rush(0.9, 1500, 11000) * np.minimum(1, t / 0.03) * np.exp(-t / 0.35)
        return lay(1.3, (0, 0.8, air), (0.55 if shuts else 0.08, 0.9, bump(95, 0.05)), (0.56 if shuts else 0.1, 0.5, modes([310, 640, 1220], [0.06, 0.04, 0.03], [1, 0.7, 0.5], 0.3)))
    if shuts:
        panel = modes([148, 236, 410, 690], [0.05, 0.035, 0.02, 0.015], [1, 0.7, 0.45, 0.25], 0.35)
        return lay(0.5, (0, 0.35, rush(0.05, 200, 1500) * np.linspace(0, 1, int(0.05 * RATE))), (0.045, 1.0, bump(72, 0.045)), (0.045, 0.5, panel), (0.05, 0.4, click(1500)), (0.075, 0.25, click(1100)))
    t = time(0.32)
    hinge = signal.sawtooth(2 * np.pi * np.cumsum(170 + 60 * np.sin(2 * np.pi * 2.3 * t)) / RATE) * np.sin(np.pi * t / 0.32) ** 2
    return lay(0.6, (0, 0.7, click(1250)), (0.05, 0.9, click(900)), (0.06, 0.3, bump(110, 0.03)), (0.14, 0.05, band(hinge[:, None], 500, 3000, 2)[:, 0]))


def make(register):
    save = lambda name, x, db=-3.0, group="Effects": register.save(name, peak(edges(x[:, None] if x.ndim == 1 else x), db), group=group)
    for ground in ("Asphalt", "Concrete", "Laterite", "Gravel", "Grass", "Mud", "Metal"):
        for i in range(6):
            save(f"Step{ground}{i}", band(step(ground)[:, None], 45, 13000, 1))
    for i in range(4):
        save(f"StepWater{i}", water(0.45, 0.15))
        save(f"Stroke{i}", water(0.8, 0.45) * np.minimum(1, time(0.8) / 0.12))
        save(f"Cloth{i}", rush(0.22, 900, 7000) * np.sin(np.pi * time(0.22) / 0.22) ** 2 * (0.5 + 0.5 * np.abs(np.sin(2 * np.pi * rng.uniform(9, 16) * time(0.22)))), -12)
        save(f"BreathIn{i}", breath(False), -8, "Voices")
        save(f"BreathOut{i}", breath(True), -6, "Voices")
        t = time(0.24)
        save(f"Whoosh{i}", rush(0.24, 260, 2800) * np.exp(-((t - 0.10) / 0.045) ** 2))
        save(f"Grab{i}", lay(0.3, (0, 1, rush(0.05, 300, 3500) * np.exp(-time(0.05) / 0.009) * 2.5), (0, 0.6, bump(130, 0.025)), (0.05, 0.25, rush(0.16, 1200, 6000) * np.exp(-time(0.16) / 0.05))))
    for i in range(3):
        save(f"Splash{i}", water(1.6, 1.0))
        save(f"Land{i}", lay(0.45, (0, 1.0, bump(68, 0.05, 0.4)), (0.004, 0.7, step("Asphalt")), (0.045, 0.6, step("Asphalt")), (0.05, 0.25, rush(0.2, 900, 6000) * np.exp(-time(0.2) / 0.05))))
        save(f"Block{i}", lay(0.2, (0, 0.8, rush(0.05, 150, 1800) * np.exp(-time(0.05) / 0.012) * 2.5), (0, 0.7, bump(120, 0.03, 0.2))))
        save(f"Thump{i}", lay(0.7, (0, 1.0, bump(62, 0.07, 0.5)), (0, 0.6, rush(0.1, 120, 1600) * np.exp(-time(0.1) / 0.02) * 2), (0.01, 0.35, modes([170, 290, 520], [0.08, 0.06, 0.03], [1, 0.7, 0.4], 0.4))))
        save(f"CrashSmall{i}", crash(0.25), group="Vehicles")
        save(f"CrashBig{i}", crash(1.0), -1, "Vehicles")
        save(f"Bottom{i}", lay(0.35, (0, 1, bump(80, 0.035)), (0, 0.45, modes([240, 530, 910], [0.03, 0.02, 0.015], [1, 0.6, 0.4], 0.25)), (0.03, 0.2, modes([1300, 2100], [0.02, 0.01], [1, 0.6], 0.1))), group="Vehicles")
        save(f"DoorOpen{i}", door("Car", False), group="Vehicles")
        save(f"DoorShut{i}", door("Car", True), group="Vehicles")
    save("DoorBusOpen", door("Bus", False), group="Vehicles")
    save("DoorBusShut", door("Bus", True), group="Vehicles")
    t = time(0.55)
    ratchet = rush(0.55, 1500, 7000) * (np.sin(2 * np.pi * 46 * t) > 0.4) * np.sin(np.pi * t / 0.55)
    save("BeltOn", lay(0.95, (0, 0.6, ratchet), (0.70, 1.0, modes([1900, 3300, 5200], [0.014, 0.01, 0.006], [1, 0.7, 0.5], 0.1)), (0.74, 0.8, modes([1500, 2900], [0.016, 0.01], [1, 0.6], 0.1))), -8)
    save("BeltOff", lay(0.7, (0, 1.0, modes([1700, 3100, 4700], [0.014, 0.01, 0.006], [1, 0.7, 0.5], 0.1)), (0.08, 0.5, ratchet[::-1])), -8)

    # A bronze bell in a temple yard, and the clock tower. The pitches of the parts are those of a bell: hum, prime, tierce, quint, nominal.
    for name, prime, falls in (("TempleBell", 412.0, 1.5), ("Chime", 311.0, 2.0)):
        f = prime * np.array([0.5, 1.0, 1.003, 1.19, 1.5, 2.0, 2.007, 2.66, 3.01, 4.17, 5.43])
        x = modes(f, falls * np.array([2.2, 1.4, 1.4, 1.0, 0.7, 0.6, 0.6, 0.35, 0.3, 0.2, 0.12]), [0.5, 0.9, 0.5, 0.6, 0.35, 0.7, 0.4, 0.3, 0.25, 0.2, 0.15], 6.0)
        x += np.pad(rush(0.02, 1500, 7000) * np.exp(-time(0.02) / 0.004) * 1.5, (0, len(x) - int(0.02 * RATE)))
        save(name, x * np.minimum(1, (6.0 - time(6.0)) / 1.5), group="Surroundings")

    # Blows and voices: recordings under CC0 that were cut for the first version of the game (pipeline/sounds.py and CREDITS.md).
    old = GAME / "assets" / "sounds"
    for target, source, count, group in (("Punch", "punch", 4, "Effects"), ("HurtMan", "hurt_m", 5, "Voices"), ("HurtWoman", "hurt_f", 3, "Voices"), ("ShoutMan", "shout_m", 3, "Voices"), ("ShoutWoman", "shout_f", 1, "Voices")):
        for i in range(count):
            save(f"{target}{i}", read(old / f"{source}_{i}.wav"), group=group)


OWN_VOICES = [dict(title=t, author=a, address=f"https://opengameart.org/content/{p}", licence="CC0 1.0", licence_address="https://creativecommons.org/publicdomain/zero/1.0/", used_for=u) for t, a, p, u in (
    ("37 hits/punches", "Independent.nu", "37-hitspunches", ["Punch0", "Punch1", "Punch2", "Punch3"]),
    ("15 vocal male strain/hurt/pain/jump sounds", "qubodup", "15-vocal-male-strainhurtpainjump-sounds", [f"HurtMan{i}" for i in range(5)]),
    ("Male Grunt/Yelling sounds", "HaelDB", "male-gruntyelling-sounds", [f"ShoutMan{i}" for i in range(3)]),
    ("Female Hurt Grunts & Groans", "Nocturnal_Vanguard", "female-hurt-grunts-groans", [f"HurtWoman{i}" for i in range(3)]),
    ("Female Scream 1", "Nocturnal_Vanguard", "female-scream-1", ["ShoutWoman0"]))]
