"""Music for the radio in a shop: two short pieces of our own in the six-eight of a baila, played by synthetic guitars, organ, bass and drums."""
import numpy as np
from scipy import signal

from sound_tools import RATE, band, level

rng = np.random.default_rng(5)
SCALE = [0, 2, 4, 5, 7, 9, 11]


def pitch(semitones):
    return 440 * 2 ** (semitones / 12)


def pluck(f, seconds, bright=0.5):
    """A string: noise that goes round in a loop and gets duller (Karplus and Strong)."""
    n = int(RATE / f)
    x = np.zeros(int(seconds * RATE))
    x[:n] = rng.uniform(-1, 1, n)
    a = np.zeros(n + 2)
    a[0], a[n], a[n + 1] = 1, -0.996 * bright, -0.996 * (1 - bright)
    return signal.lfilter([1], a, x) * np.minimum(1, np.arange(len(x))[::-1] / 400)


def organ(f, seconds):
    t = np.arange(int(seconds * RATE)) / RATE
    f = f * (1 + 0.004 * np.sin(2 * np.pi * 5.6 * t))
    p = 2 * np.pi * np.cumsum(f) / RATE
    x = np.sin(p) + 0.6 * np.sin(2 * p) + 0.4 * np.sin(3 * p) + 0.25 * np.sin(4 * p) + 0.15 * np.sin(6 * p)
    return x * np.minimum(1, t / 0.012) * np.minimum(1, (seconds - t) / 0.05)


def drum(f, fall, noise):
    t = np.arange(int(0.22 * RATE)) / RATE
    return np.sin(2 * np.pi * np.cumsum(f * (1 + 0.6 * np.exp(-t / 0.02))) / RATE) * np.exp(-t / fall) + noise * rng.normal(size=len(t)) * np.exp(-t / 0.02)


def piece(key, chords, tune, eighth, rounds):
    """`chords`: a step of the scale for each bar. `tune`: for each bar six eighths, a step of the scale, None to rest, "-" to hold."""
    bar = 6 * eighth
    n = int(len(chords) * rounds * bar * RATE)
    out = np.zeros(n)

    def put(at, x, much):
        i = (int(at * RATE) + np.arange(len(x))) % n              # the end rings on into the beginning
        np.add.at(out, i, x * much)

    note = lambda step, octave: key + SCALE[step % 7] + 12 * (step // 7 + octave)
    for r in range(rounds):
        for b, chord in enumerate(chords):
            at = (r * len(chords) + b) * bar
            for k, much in ((0, 1.0), (3, 0.8), (5, 0.5)):
                put(at + k * eighth, pluck(pitch(note(chord + (4 if k == 3 else 0), -3)), 0.5, 0.75), 0.9 * much)
            for k in (1, 2, 4, 5):                                # the guitar answers the bass
                for s in (0, 2, 4):
                    put(at + k * eighth + 0.006 * s, pluck(pitch(note(chord + s, -1)), 0.28, 0.45), 0.22 * (1.2 if k in (2, 5) else 0.8))
            for k, f, fall, hiss, much in ((0, 95, 0.09, 0.05, 1.0), (2, 210, 0.05, 0.3, 0.5), (3, 120, 0.08, 0.05, 0.7), (4, 210, 0.05, 0.3, 0.5), (5, 260, 0.04, 0.4, 0.6)):
                put(at + (k + (0.0 if k in (0, 3) else rng.normal(0, 0.03))) * eighth, drum(f, fall, hiss), 0.55 * much)
            for k in range(6):
                put(at + k * eighth, band(rng.normal(size=(1200, 1)), 6000, 14000, 2)[:, 0] * np.exp(-np.arange(1200) / 260), 0.35 if k % 3 == 0 else 0.2)
            steps = tune[(b + (len(chords) if r % 2 else 0)) % len(tune)]
            k = 0
            while k < 6:
                long = 1
                while k + long < 6 and steps[k + long] == "-":
                    long += 1
                if steps[k] not in (None, "-"):
                    voice = organ(pitch(note(steps[k], 0)), long * eighth * 0.94) * 0.20 if r % 4 < 2 else pluck(pitch(note(steps[k], 0)), long * eighth + 0.25, 0.6) * 0.8
                    put(at + k * eighth, voice, 1)
                k += long
    return out


def make(register):
    first = piece(-7, [0, 0, 3, 4, 0, 5, 4, 0], [
        [4, "-", 4, 5, "-", 4], [2, "-", 4, 0, "-", "-"], [3, "-", 3, 5, "-", 3], [4, "-", "-", None, 1, 2], [4, "-", 4, 7, "-", 6], [5, "-", 4, 5, "-", "-"], [6, "-", 5, 4, "-", 3], [2, "-", "-", None, None, None],
        [7, "-", 7, 6, "-", 5], [4, "-", 2, 4, "-", "-"], [5, "-", 5, 3, "-", 5], [4, "-", "-", None, 4, 5], [6, "-", 6, 7, "-", 4], [5, "-", 4, 2, "-", "-"], [1, "-", 2, 3, "-", 1], [0, "-", "-", "-", None, None]], 0.163, 5)
    second = piece(-4, [0, 5, 3, 4, 0, 3, 4, 0], [
        [None, 0, 2, 4, "-", 2], [5, "-", 4, 2, "-", "-"], [None, 3, 4, 5, "-", 3], [4, "-", 2, 1, "-", "-"], [None, 0, 2, 4, "-", 7], [5, "-", "-", 3, 4, 5], [4, "-", 3, 2, "-", 1], [0, "-", "-", "-", None, None],
        [None, 7, 7, 6, "-", 4], [5, "-", 7, 9, "-", "-"], [None, 8, 7, 5, "-", 3], [4, "-", 6, 8, "-", "-"], [7, "-", 6, 4, "-", 2], [3, "-", "-", 5, 4, 3], [2, "-", 1, 6, "-", 1], [0, "-", "-", "-", None, None]], 0.185, 4)
    for i, x in enumerate((first, second)):
        # A small loudspeaker on a shelf, turned up a little too far.
        x = level(band(x[:, None], 260, 5200, 2), -20)
        register.save(f"Radio{i}", 0.85 * np.tanh(1.8 * x) / np.tanh(1.8), rate=22050, looping=True, group="Music")
