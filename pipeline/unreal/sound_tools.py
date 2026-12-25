"""Cutting, cleaning and saving sounds. A sound is an array of floats, one row for each sample and one column for each channel."""
import json
import wave
from pathlib import Path

import numpy as np
from scipy import signal
from scipy.io import wavfile

import sound_sources as sources

RATE = 48000
OUT = Path(__file__).resolve().parents[2] / "data" / "work" / "unreal" / "sound"
WAVES = OUT / "waves"
MODELS = OUT / "models"                    # written by the test program of OrbitCore, see sound.py


def read(file):
    rate, x = wavfile.read(file)
    x = x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1)
    x = x if x.ndim == 2 else x[:, None]
    return x if rate == RATE else signal.resample_poly(x, RATE, rate, axis=0)


def cut(name, start=0.0, end=None):
    """A part of a recording, in seconds."""
    x = read(sources.path(name))
    return x[int(start * RATE):None if end is None else int(end * RATE)]


def band(x, low=None, high=None, order=4):
    """Keeps what is between two pitches. Runs both ways, so nothing moves in time."""
    kind, at = ("bandpass", [low, high]) if low and high else ("highpass", low) if low else ("lowpass", high)
    return signal.sosfiltfilt(signal.butter(order, at, kind, fs=RATE, output="sos"), x, axis=0)


def level(x, rms_db):
    """Brings a layer to a loudness, by the ear: low and very high pitches count less."""
    heard = band(x, 250, 9000, 1)
    return x * 10 ** (rms_db / 20) / max(np.sqrt((heard ** 2).mean()), 1e-9)


def peak(x, db=-3.0):
    return x * 10 ** (db / 20) / max(np.abs(x).max(), 1e-9)


def even(x, seconds=1.5, strength=0.7):
    """Holds what comes and goes at about one loudness, so that no single event of a layer is recognised when it comes round again."""
    k = int(seconds * RATE)
    size = np.sqrt(signal.fftconvolve((x ** 2).mean(axis=1), signal.windows.hann(k) / signal.windows.hann(k).sum(), "same").clip(1e-12))
    return x * ((np.median(size) / size) ** strength)[:, None]


def calm(x, over=3.5):
    """Rounds off single knocks and clicks that stand far out of a layer."""
    k = int(0.02 * RATE)
    size = np.sqrt(signal.fftconvolve((x ** 2).mean(axis=1), signal.windows.hann(k) / signal.windows.hann(k).sum(), "same").clip(1e-12))
    return x * np.minimum(1, over * np.median(size) / size)[:, None]


def loop(x, fade=3.0):
    """Lets the end run into the beginning."""
    n = int(fade * RATE)
    up = np.sin(np.linspace(0, np.pi / 2, n))[:, None]
    y = x[:-n].copy()
    y[:n] = y[:n] * up + x[-n:] * up[::-1]
    return y


def edges(x, rise=0.004, fall=0.05):
    a, b = max(1, int(rise * RATE)), max(1, min(int(fall * RATE), len(x)))
    x = x.copy()
    x[:a] *= np.linspace(0, 1, a)[:, None]
    x[-b:] *= (np.cos(np.linspace(0, np.pi, b)) * 0.5 + 0.5)[:, None]
    return x


def clean(x, floor_db=-26, quiet=25, much=1.7):
    """Turns down each pitch whenever it is no louder than the background of the recording."""
    f, t, s = signal.stft(x, RATE, nperseg=2048, noverlap=1536, axis=0)
    power = np.abs(s).mean(axis=1) ** 2
    noise = np.percentile(power, quiet, axis=1, keepdims=True) * much
    gain = np.clip(1 - noise / np.maximum(power, 1e-15), 0, 1)
    gain = signal.convolve2d(gain, np.ones((3, 5)) / 15, "same", "symm")
    gain = np.maximum(gain, 10 ** (floor_db / 20))
    return signal.istft(s * gain[:, None, :], RATE, nperseg=2048, noverlap=1536, time_axis=2, freq_axis=0)[1].T[:len(x)]


def bursts(x, gap=0.8, least=0.25, most=7.0, over_db=9):
    """Where something calls: (start, end, how far it stands out) in samples, the clearest first."""
    k = int(0.03 * RATE)
    size = np.sqrt(signal.fftconvolve((x ** 2).mean(axis=1), np.ones(k) / k, "same").clip(1e-14))
    quiet = np.percentile(size, 20)
    on = size > quiet * 10 ** (over_db / 20)
    at = np.flatnonzero(np.diff(np.concatenate([[0], on.astype(int), [0]])))
    parts = []
    for a, b in zip(at[::2], at[1::2]):
        if parts and a - parts[-1][1] < gap * RATE and b - parts[-1][0] < most * RATE:
            parts[-1][1] = b
        else:
            parts.append([a, b])
    found = [(a, b, size[a:b].mean() / quiet) for a, b in parts if least * RATE < b - a]
    return sorted(((a, min(b, a + int(most * RATE)), s) for a, b, s in found), key=lambda p: -p[2])


class Register:
    """What was made, for the importer in unreal/Scripts/content/sound.py, and from what, for the credits."""

    def __init__(self):
        self.sounds, self.used = {}, {}
        WAVES.mkdir(parents=True, exist_ok=True)

    def save(self, name, x, rate=RATE, looping=False, group="Effects", of=()):
        """`of`: the recordings it was cut from. Without any it is our own work."""
        x = np.asarray(x, float)
        x = x if x.ndim == 2 else x[:, None]
        if rate != RATE:
            turned = signal.resample_poly(np.tile(x, (3, 1)) if looping else x, rate, RATE, axis=0)
            x = turned[len(turned) // 3:2 * len(turned) // 3] if looping else turned
        if not np.isfinite(x).all() or np.abs(x).max() > 1.0001:
            raise ValueError(f"{name}: goes up to {np.abs(x).max():.2f}")
        # A jump where it starts, stops or comes round again would be a click.
        jump = np.abs(x[0] - x[-1]).max() - 8 * np.abs(np.diff(x, axis=0)).mean() if looping else max(np.abs(x[0]).max(), np.abs(x[-1]).max())
        if jump > 0.02:
            raise ValueError(f"{name}: clicks at its ends ({jump:.3f})")
        rng = np.random.default_rng(1)
        x = np.round(x * 32766 + rng.random(x.shape) - rng.random(x.shape)).clip(-32768, 32767).astype("<i2")
        with wave.open(str(WAVES / f"{name}.wav"), "wb") as f:
            f.setnchannels(x.shape[1])
            f.setsampwidth(2)
            f.setframerate(rate)
            f.writeframes(x.tobytes())
        self.sounds[name] = dict(loop=looping, group=group, seconds=round(len(x) / rate, 3), channels=x.shape[1], rate=rate)
        for source in of:
            self.used.setdefault(source, []).append(name)

    def write(self, more):
        """`more`: credits of sounds that are not in sound_sources."""
        (OUT / "sound.json").write_text(json.dumps(self.sounds, indent=1, sort_keys=True))
        credits = [dict(sources.credit(s), used_for=sorted(names)) for s, names in sorted(self.used.items())] + more
        (OUT / "credits.json").write_text(json.dumps(credits, indent=1, ensure_ascii=False))
        return credits
