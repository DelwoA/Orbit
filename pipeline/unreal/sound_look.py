"""Pictures of sounds: the wave on top and the spectrum below, one row for each file, 40 Hz to 16 kHz on a log scale.

Usage: sound_look.py <picture.png> <file.wav[@start,seconds]> ...
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from scipy import signal
from scipy.io import wavfile

WIDE, HIGH, WAVE = 1500, 210, 46


def read(file):
    """The sound as numbers from -1 to 1, one row for each sample, and its rate."""
    rate, x = wavfile.read(file)
    x = x.astype(np.float32) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1)
    return rate, x if x.ndim == 2 else x[:, None]


def picture(rate, x, title):
    mono = x.mean(axis=1)
    size = 4096 if len(mono) > rate * 6 else 2048
    step = max(1, (len(mono) - size) // WIDE)
    f, _, s = signal.stft(mono, rate, nperseg=size, noverlap=size - step, boundary=None, padded=False)
    level = 20 * np.log10(np.abs(s) + 1e-7)
    rows = np.geomspace(16000 if rate >= 32000 else rate / 2.1, 40, HIGH)
    level = level[np.clip(np.searchsorted(f, rows), 0, len(f) - 1)][:, np.linspace(0, level.shape[1] - 1, WIDE).astype(int)]
    v = np.clip((level + 100) / 75, 0, 1)
    rgb = np.stack([np.clip(v * 2.2 - 0.5, 0, 1), np.clip(v * 1.8 - 0.7, 0, 1), np.clip(np.sin(v * 2.6) * 0.8, 0, 1)], -1)
    im = Image.new("RGB", (WIDE, HIGH + WAVE + 14))
    im.paste(Image.fromarray((rgb * 255).astype(np.uint8)), (0, WAVE + 14))
    d = ImageDraw.Draw(im)
    edges = np.linspace(0, len(mono), WIDE + 1).astype(int)
    for i in range(WIDE):
        part = mono[edges[i]:max(edges[i + 1], edges[i] + 1)]
        d.line([(i, 14 + WAVE / 2 * (1 - part.max())), (i, 14 + WAVE / 2 * (1 - part.min()))], fill=(120, 210, 150))
    peak, rms = np.abs(x).max(), np.sqrt((x ** 2).mean())
    d.text((4, 1), f"{title}   {len(mono) / rate:.1f} s   peak {20 * np.log10(peak + 1e-9):.1f} dB   rms {20 * np.log10(rms + 1e-9):.1f} dB   {x.shape[1]} ch", fill="white")
    for hz in (100, 300, 1000, 3000, 10000):
        y = WAVE + 14 + int(np.searchsorted(-rows, -hz))
        d.line([(0, y), (8, y)], fill="white")
        d.text((10, y - 6), str(hz), fill="white")
    return im


def sheet(target, wanted):
    """`wanted`: file names, each with an optional part of it as @start,seconds."""
    rows = []
    for w in wanted:
        file, _, part = str(w).partition("@")
        rate, x = read(file)
        if part:
            start, seconds = (float(v) for v in part.split(","))
            x = x[int(start * rate):int((start + seconds) * rate)]
        rows.append(picture(rate, x, Path(file).stem + (f" @{part}" if part else "")))
    all_ = Image.new("RGB", (WIDE, sum(r.height + 4 for r in rows)))
    y = 0
    for r in rows:
        all_.paste(r, (0, y))
        y += r.height + 4
    all_.save(target)


if __name__ == "__main__":
    sheet(sys.argv[1], sys.argv[2:])
