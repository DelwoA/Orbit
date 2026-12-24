"""Make every sound of the game from scratch: engines, horns, birds, frogs, rain, and the bread van's tune."""
import wave

import numpy as np

from config import GAME

RATE = 32000
OUT = GAME / "assets" / "sounds"
rng = np.random.default_rng(3)


def save(name, x, peak=0.8):
    x = np.asarray(x, float)
    x = x / max(np.abs(x).max(), 1e-9) * peak
    with wave.open(str(OUT / f"{name}.wav"), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes((x * 32767).astype("<i2").tobytes())


def time(seconds):
    return np.arange(int(seconds * RATE)) / RATE


def noise(n, low, high, slope=0.0):
    """Noise between two frequencies. It is built from whole waves, so it loops without a click."""
    f = np.fft.rfftfreq(n, 1 / RATE)
    s = rng.normal(size=len(f)) + 1j * rng.normal(size=len(f))
    s *= np.where((f >= low) & (f <= high), np.maximum(f, 1.0) ** -slope, 0)
    x = np.fft.irfft(s, n)
    return x / np.abs(x).max()


def loop_filter(x, shape):
    """Apply a frequency curve to a looping sound."""
    f = np.fft.rfftfreq(len(x), 1 / RATE)
    return np.fft.irfft(np.fft.rfft(x) * shape(f), len(x))


def engine(name, fires, cycle, sharp, rough, body, hiss, seconds=2.0):
    """`fires` explosions per second, repeating unevenly every `cycle` cylinders; body = list of (frequency, width, gain)."""
    n = int(seconds * RATE)
    count = int(fires * seconds) // cycle * cycle
    x = np.zeros(n)
    uneven = 1 + rough * rng.normal(size=cycle)
    late = rough * 0.12 * rng.normal(size=cycle)
    for i in range(count):
        at = (i + late[i % cycle]) * n / count
        k = np.arange(int(n / count * 1.6))
        pulse = np.exp(-k / RATE * sharp) * np.sin(2 * np.pi * k / RATE * 95 * (1 + 0.03 * uneven[i % cycle]))
        pulse += 0.5 * np.exp(-k / RATE * sharp * 2.5) * rng.normal(size=len(k)) * hiss
        np.add.at(x, (int(at) + k) % n, pulse * uneven[i % cycle] * (1 + 0.06 * rng.normal()))
    x = loop_filter(x, lambda f: sum(g / (1 + ((f - c) / w) ** 2) for c, w, g in body) / (1 + (f / 5200) ** 4))
    save(name, np.tanh(2.2 * x / np.abs(x).max()))


def tone(freqs, seconds, attack=0.015, release=0.05, harmonics=6, fall=1.1):
    t = time(seconds)
    x = sum(np.sin(2 * np.pi * f * h * t + h) / h ** fall for f in freqs for h in range(1, harmonics + 1))
    return x * np.clip(t / attack, 0, 1) * np.clip((seconds - t) / release, 0, 1)


def put(track, x, at, gain=1.0):
    i = (int(at * RATE) + np.arange(len(x))) % len(track)
    np.add.at(track, i, x * gain)


def chirp(f0, f1, seconds, wobble=0.0, speed=30.0):
    t = time(seconds)
    f = f0 + (f1 - f0) * t / seconds + wobble * np.sin(2 * np.pi * speed * t)
    return np.sin(2 * np.pi * np.cumsum(f) / RATE) * np.sin(np.pi * t / seconds) ** 0.7


def koel():
    """The rising 'ko-el' whistle heard all over the south of the island."""
    parts = []
    for i in range(6):
        f = 780 * 1.075 ** i
        parts += [chirp(f, f * 1.05, 0.14), np.zeros(int(0.03 * RATE)), chirp(f * 1.35, f * 1.62, 0.42), np.zeros(int(0.42 * RATE))]
    x = np.concatenate(parts)
    return x * np.linspace(0.4, 1, len(x))


def crow():
    t = time(0.34)
    f = 520 + 90 * np.sin(np.pi * t / 0.34)
    x = np.sign(np.sin(2 * np.pi * np.cumsum(f) / RATE)) * (0.7 + 0.3 * np.sign(np.sin(2 * np.pi * 68 * t)))
    return loop_filter(x, lambda q: 1 / (1 + ((q - 1500) / 700) ** 2)) * np.sin(np.pi * t / 0.34) ** 0.5


def day():
    x = noise(24 * RATE, 200, 1600, 0.8) * 0.045 + noise(24 * RATE, 3000, 9000, 0.4) * 0.012
    for _ in range(46):                                      # small birds
        f = rng.uniform(2600, 5200)
        at = rng.uniform(0, 24)
        for k in range(rng.integers(2, 7)):
            put(x, chirp(f, f * rng.uniform(0.8, 1.25), rng.uniform(0.05, 0.12), 120, 40), at + k * rng.uniform(0.11, 0.19), rng.uniform(0.02, 0.10))
    for at in (5.2, 6.0, 6.7, 17.4, 18.1):
        put(x, crow(), at, 0.05)
    put(x, koel(), 10.0, 0.06)
    return x


def night():
    n = 16 * RATE
    t = np.arange(n) / RATE
    x = noise(n, 150, 900, 0.8) * 0.03
    for f, rate, g in ((4300, 14, 0.05), (4720, 11, 0.04), (5350, 17, 0.03), (3500, 7, 0.02)):
        gate = np.clip(np.sin(2 * np.pi * rate * t), 0, 1) ** 2 * (0.6 + 0.4 * np.sin(2 * np.pi * t / 16 * rng.integers(2, 6)))
        x += np.sin(2 * np.pi * f * t) * gate * g
    for _ in range(40):                                      # frogs
        f = rng.uniform(420, 980)
        at = rng.uniform(0, 16)
        for k in range(rng.integers(2, 6)):
            tt = time(0.10)
            put(x, np.sin(2 * np.pi * f * tt) * (np.sin(2 * np.pi * 55 * tt) > 0) * np.sin(np.pi * tt / 0.10), at + 0.2 * k, rng.uniform(0.02, 0.09))
    return x


def tune():
    """Opening of Beethoven's Fuer Elise the way a cheap bread van chime plays it."""
    e5, ds5, b4, d5, c5, a4, c4, e4, gs4 = 659.3, 622.3, 493.9, 587.3, 523.3, 440.0, 261.6, 329.6, 415.3
    beat = 0.17
    line = [(e5, 1), (ds5, 1), (e5, 1), (ds5, 1), (e5, 1), (b4, 1), (d5, 1), (c5, 1), (a4, 3), (c4, 1), (e4, 1), (a4, 1), (b4, 3), (e4, 1), (gs4, 1), (b4, 1),
            (c5, 3), (e4, 1), (e5, 1), (ds5, 1), (e5, 1), (ds5, 1), (e5, 1), (b4, 1), (d5, 1), (c5, 1), (a4, 3), (c4, 1), (e4, 1), (a4, 1), (b4, 3), (e4, 1), (c5, 1), (b4, 1), (a4, 5)]
    out = np.zeros(int((sum(n for _, n in line) * beat + 1.2) * RATE))
    at = 0.0
    for f, n in line:
        t = time(min(n * beat + 0.25, 0.9))
        x = (np.sign(np.sin(2 * np.pi * 2 * f * t)) * 0.4 + np.sin(2 * np.pi * 2 * f * t)) * np.exp(-t * 5.5)
        put(out, x, at)
        at += n * beat
    f = np.fft.rfftfreq(len(out), 1 / RATE)
    return np.fft.irfft(np.fft.rfft(out) * (f > 500) / (1 + (f / 4200) ** 4), len(out))       # a small tin loudspeaker


def hit(low, high, fade, seconds, boom=0.0):
    t = time(seconds)
    return noise(len(t), low, high, 0.5) * np.exp(-t * fade) + boom * np.sin(2 * np.pi * 62 * t * np.exp(-t * 2)) * np.exp(-t * 9)


def bell(f, seconds=3.4):
    """One stroke of the tower bell: partials that do not line up, the high ones dying first."""
    t = time(seconds)
    return sum(g * np.sin(2 * np.pi * f * k * t) * np.exp(-t * d) for k, g, d in
               ((0.5, 0.5, 0.9), (1.0, 1.0, 1.3), (1.19, 0.6, 1.7), (1.5, 0.35, 2.2), (2.0, 0.6, 2.6), (2.74, 0.3, 4.0), (4.07, 0.2, 6.5)))


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    engine("tuk", 26, 2, 75, 0.35, [(120, 80, 1.0), (430, 160, 0.9), (1250, 500, 0.5)], 0.9)
    engine("bike", 34, 2, 95, 0.22, [(140, 70, 1.0), (380, 200, 0.7), (1700, 700, 0.35)], 0.6)
    engine("car", 78, 4, 170, 0.10, [(95, 60, 1.0), (240, 120, 0.7), (900, 500, 0.18)], 0.25)
    engine("diesel", 50, 6, 130, 0.22, [(75, 50, 1.0), (210, 110, 0.9), (1500, 900, 0.35)], 1.1)
    save("horn_car", tone([415, 523], 0.55))
    save("horn_tuk", tone([587, 594], 0.32, harmonics=9, fall=0.8))
    save("horn_bus", tone([311, 370, 466], 1.1, attack=0.05, harmonics=10, fall=0.7))
    n = 3 * RATE
    save("skid", noise(n, 700, 2600, 0.3) * (1 + 0.4 * noise(n, 5, 40)), 0.6)
    save("wind", noise(4 * RATE, 60, 900, 1.0) * (1 + 0.3 * noise(4 * RATE, 0.5, 3)), 0.7)
    save("rain", noise(5 * RATE, 500, 12000, 0.35) + 0.4 * noise(5 * RATE, 100, 700, 0.6), 0.6)
    t = time(5.0)
    save("thunder", noise(len(t), 25, 260, 0.9) * (np.exp(-t * 0.9) + 0.6 * np.exp(-((t - 1.1) / 0.5) ** 2)) * np.clip(t / 0.08, 0, 1))
    for i in range(4):
        save(f"step_{i}", hit(180, 3200, 46, 0.16, 0.25), 0.5)
    save("door", np.concatenate([hit(300, 5000, 70, 0.10), hit(70, 1500, 26, 0.35, 0.9)]), 0.7)
    save("thump", hit(60, 3500, 11, 0.7, 1.2), 0.9)
    save("day", day(), 0.5)
    save("night", night(), 0.5)
    save("bread_tune", tune(), 0.6)
    save("chime", bell(392.0) * np.clip(time(3.4) / 0.003, 0, 1), 0.7)
    print("sounds:", ", ".join(sorted(p.stem for p in OUT.glob("*.wav"))))
    save("latch", np.concatenate([hit(500, 6000, 130, 0.05), hit(250, 4200, 80, 0.09, 0.6)]), 0.6)
    t = time(0.75)
    save("starter", noise(len(t), 90, 2400, 0.6) * (0.35 + np.clip(np.sin(2 * np.pi * 9.5 * t), 0, 1)) * np.clip(t / 0.03, 0, 1) * np.clip((0.75 - t) / 0.12, 0, 1), 0.6)
    t = time(0.26)
    save("whoosh", noise(len(t), 250, 2600, 0.7) * np.exp(-((t - 0.11) / 0.05) ** 2), 0.6)
    save("block", hit(120, 1600, 48, 0.14, 0.8), 0.7)
