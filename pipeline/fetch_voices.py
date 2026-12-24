"""Download the recorded punches and voices (all CC0, from opengameart.org), cut out the parts the game uses and save them as sounds.

Needs ffmpeg and bsdtar (part of macOS)."""
import subprocess
import urllib.request

import numpy as np

from config import RAW
from sounds import OUT, RATE, save

SITE = "https://opengameart.org/sites/default/files/"
FILES = {
    "hits": "independent_nu_ljudbank-hits_and_punches.7z",        # opengameart.org/content/37-hitspunches, by Independent.nu
    "men": "slightscreams.7z",                                    # opengameart.org/content/15-vocal-male-strainhurtpainjump-sounds, by qubodup
    "yells": "yelling%20sounds.zip",                              # opengameart.org/content/male-gruntyelling-sounds, by HaelDB
    "women": "female_hurt_grunts_groans_1.ogg",                   # opengameart.org/content/female-hurt-grunts-groans, by Nocturnal_Vanguard
    "scream": "female_scream_1.ogg",                              # opengameart.org/content/female-scream-1, by Nocturnal_Vanguard
}
# sound in the game: (download, file inside it, first second, length)
PICKS = {
    "punch_0": ("hits", "hits/hit22.mp3.flac", 0.20, 0.32), "punch_1": ("hits", "hits/hit26.mp3.flac", 0.15, 0.34),
    "punch_2": ("hits", "hits/hit28.mp3.flac", 0.13, 0.32), "punch_3": ("hits", "hits/hit30.mp3.flac", 0.12, 0.34),
    "hurt_m_0": ("men", "slightscream-01.flac", 0.08, 0.32), "hurt_m_1": ("men", "slightscream-03.flac", 0.13, 0.30),
    "hurt_m_2": ("men", "slightscream-08.flac", 0.04, 0.35), "hurt_m_3": ("men", "slightscream-11.flac", 0.05, 0.26),
    "hurt_m_4": ("men", "slightscream-13.flac", 0.12, 0.36),
    "hurt_f_0": ("women", "", 0.48, 0.62), "hurt_f_1": ("women", "", 2.09, 0.60), "hurt_f_2": ("women", "", 3.71, 0.42),
    "shout_m_0": ("yells", "yelling sounds/1yell1.wav", 0.30, 0.42), "shout_m_1": ("yells", "yelling sounds/1yell2.wav", 0.14, 0.55),
    "shout_m_2": ("yells", "yelling sounds/1yell14.wav", 0.07, 0.55), "shout_f_0": ("scream", "", 0.64, 0.75),
}


def fetch(key):
    folder = RAW / "voices" / key
    folder.mkdir(parents=True, exist_ok=True)
    file = folder / FILES[key].replace("%20", "_")
    if not file.exists():
        ask = urllib.request.Request(SITE + FILES[key], headers={"User-Agent": "Mozilla/5.0"})
        with urllib.request.urlopen(ask, timeout=60) as r:
            file.write_bytes(r.read(40_000_000))
    if file.suffix in (".7z", ".zip") and not (folder / "open").exists():
        (folder / "open").mkdir()
        subprocess.run(["bsdtar", "-xf", str(file), "-C", str(folder / "open")], check=True, timeout=60)
    return file


def cut(file, start, length):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-ss", str(start), "-t", str(length), "-i", str(file), "-ac", "1", "-ar", str(RATE), "-f", "f32le", "-"],
                         check=True, capture_output=True, timeout=30).stdout
    x = np.frombuffer(raw, "<f4").astype(float)
    ends = np.clip(np.minimum(np.arange(len(x)) / 60, np.arange(len(x))[::-1] / (0.05 * RATE)), 0, 1)
    return x * ends


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    for name, (key, inside, start, length) in PICKS.items():
        file = fetch(key)
        save(name, cut(file.parent / "open" / inside if inside else file, start, length), 0.8)
    print("voices:", ", ".join(PICKS))
