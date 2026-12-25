"""The recordings the game's sound is cut from, and fetching them. Only CC0 and CC BY.

Usage: sound_sources.py    fetches what is missing into data/raw/sound
"""
import subprocess
import sys
from concurrent import futures
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from config import RAW                                              # noqa: E402

FOLDER = RAW / "sound"
CC0 = ("CC0 1.0", "https://creativecommons.org/publicdomain/zero/1.0/")
BY3 = ("CC BY 3.0", "https://creativecommons.org/licenses/by/3.0/")
BY4 = ("CC BY 4.0", "https://creativecommons.org/licenses/by/4.0/")

WU, NATURE = "Wu, Tsan-Cheng", "https://www.inaturalist.org/observations/"

# Field recordings of the sound map radio aporee, as kept by archive.org: item, file, author, title, seconds to skip, seconds to take.
FIELD = {
    "town": ("aporee_63708_73349", "Allepeytraffic.flac", "Stuart Fisher", "Alleppey Traffic, Kerala", 0, 291),
    "paddy_evening": ("aporee_71995_84079", "EricDesjeuxFROGSINBANTULATNIGHTJUNE24BINAURALREC.mp3", "Eric Desjeux", "Frogs in a rice field, Java", 60, 420),
    "paddy_dusk": ("aporee_71959_84043", "ERICDESJEUX291225SUNSETSPOTINRICEFIELDSLOMBOKPART2.mp3", "Eric Desjeux", "Rice fields at sunset, Lombok", 0, 420),
    "paddy_frog": ("aporee_71996_84080", "EricDesjeuxTHELONELYFROGINBANTULJUNE24XYREC.mp3", "Eric Desjeux", "Frogs in a rice field (the lonely frog), Java", 0, 390),
    "paddy_night": ("aporee_37561_43005", "soundmap2017081113.mp3", WU, "Night in the rice fields, Bade", 0, 160),
    "lake": ("aporee_24826_28807", "SoundMap2014082846.mp3", WU, "Liyu Lake, Lake Sound", 0, 232),
    "lake_pier": ("aporee_24685_28653", "SoundMap2014082810.mp3", WU, "Liyu Lake, Near the pier", 0, 243),
    "palms": ("aporee_21778_25315", "marrakeshWindPalmen140225b.mp3", "udo noll", "Wind in palm trees, Marrakesh", 0, 180),
    "rain_leaves": ("aporee_30633_35239", "ADMatNTUThunderandRain.flac", "rossadrian", "ADM monsoon Thunder and Rain, Singapore", 0, 237),
    "rain_yard": ("aporee_39377_45721", "soundmap2018032842.mp3", WU, "Rain, Jinfeng", 0, 248),
    "rain_hall": ("aporee_38223_43714", "marchienne071012h15.mp3", "Vincent Duseigne", "Rain in an abandoned factory, Charleroi", 0, 225),
    "thunder_a": ("aporee_37020_42653", "soundmap201707113.mp3", WU, "Thunder, Bade", 0, 600),
    "thunder_b": ("aporee_29028_33423", "SoundMap201507284.mp3", WU, "Thunder sound, Xindian", 0, 272),
    "thunder_c": ("aporee_31628_37116", "soundmap2016050415.mp3", WU, "Thunder sound, Puli", 0, 212),
    "school": ("aporee_18595_21598", "SoundMap2012040519.mp3", WU, "Fuh-Hsing Primary School, Standing under a big tree", 0, 64),
    "playground": ("aporee_29096_33491", "SoundMap2015072916.mp3", WU, "Children Playground, Banqiao", 0, 196),
    "dogs": ("aporee_26274_30363", "SoundMap2014102241.mp3", WU, "Dogs barking, Magong City", 0, 204),
    # Only to compare the engine model with; nothing of them is in the game.
    "compare_workshop": ("aporee_24256_28163", "SoundMap2014072816.mp3", WU, "Motorcycle repair shop, Luodong", 0, 232),
    "compare_scooter": ("aporee_13005_15233", "scooter.flac", "Dario Giustarini", "scooter rides by, The Hague", 0, 20),
}

# Animals, from iNaturalist: file, observation, author, licence.
ANIMALS = {
    "koel_a": ("1694688.wav", 326637710, "Ram Dayal Vaishnav", BY4), "koel_b": ("1148148.mpga", 232805648, "Aryan K", BY4),
    "koel_c": ("847943.m4a", 191528570, "Ana Ka'ahanui", BY4), "koel_d": ("582164.wav", 146038004, "Donald Davesne", BY4),
    "squirrel_a": ("1562670.wav", 296693749, "P Jeganathan", BY4), "squirrel_b": ("1278573.wav", 257225120, "P Jeganathan", BY4),
    "squirrel_c": ("1716204.wav", 330799176, "P Jeganathan", BY4),
    "bulbul_a": ("1587675.wav", 302483737, "Ram Dayal Vaishnav", BY4), "bulbul_b": ("1274307.wav", 256477664, "Ashwin A", BY4),
    "bulbul_c": ("1694700.wav", 326637716, "Ram Dayal Vaishnav", BY4),
    "crow_a": ("157904.wav", 67843806, "Navaneeth Sini George", BY4), "crow_b": ("1560070.mp3", 296223205, "Nandan Sreejith", BY4),
    "crow_c": ("1232075.wav", 247889837, "Ashwin A", BY4), "crow_d": ("1001413.wav", 211424283, "Ashwin", BY4),
    "crow_e": ("1886811.wav", 353433254, "Navaneeth Sini George", BY4),
    "robin_a": ("990376.wav", 210159179, "Ashwin", BY4), "robin_b": ("1253043.wav", 252137076, "Ashwin", BY4), "robin_c": ("1856358.wav", 349474295, "Arbor Chetia", BY4),
    "myna_a": ("1560071.mp3", 296223293, "Nandan Sreejith", BY4), "myna_b": ("134673.m4a", 58685228, "Raja bandi", BY4),
    "barbet_a": ("1512278.wav", 287870222, "a contributor of iNaturalist", CC0), "barbet_b": ("1299374.wav", 260513149, "Aurelijus Narbutas", BY4),
    "barbet_c": ("1283620.wav", 258100283, "Aurelijus Narbutas", BY4),
    "lapwing_a": ("1097882.wav", 223322419, "Ashwin", BY4), "lapwing_b": ("1425649.wav", 276585943, "Ashwin A", BY4),
    "babbler_a": ("1287711.wav", 258792465, "Aurelijus Narbutas", BY4), "babbler_b": ("225167.wav", 79258798, "Firos AK", BY4),
    "coucal_a": ("1312321.wav", 262549584, "Ashwin A", BY4), "coucal_b": ("466856.m4a", 121069614, "Peggy Newman", BY4),
    "kingfisher_a": ("1001414.wav", 211453422, "Ashwin", BY4), "kingfisher_b": ("1287062.m4a", 258702900, "Aurelijus Narbutas", BY4),
    "tailorbird_a": ("1257873.wav", 253239426, "Ashwin", BY4), "tailorbird_b": ("995068.wav", 210712961, "Ashwin", BY4),
    "dog_a": ("1234443.wav", 248369496, "a contributor of iNaturalist", CC0), "dog_b": ("297588.wav", 92663106, "Ramnarayan K", BY4),
    "dog_c": ("270795.m4a", 86198175, "a contributor of iNaturalist", CC0),
    "rooster_a": ("1308345.mp3", 261891862, "a contributor of iNaturalist", CC0), "rooster_b": ("62146.m4a", 40129075, "srsvivos", BY4),
    "gecko_a": ("1406740.wav", 273943213, "Wich'yanan (Jay) Limparungpatthanakij", BY4), "gecko_b": ("922618.wav", 201755516, "a contributor of iNaturalist", CC0),
    "toad_a": ("310166.wav", 96372359, "P Jeganathan", BY4), "toad_b": ("2024288.wav", 372115844, "lunarjade", BY4),
    "frog_a": ("1141996.wav", 231336909, "Ashwin Viswanathan", BY4), "frog_b": ("178086.mp3", 72247095, "Stuart Fisher", BY4),
    "frog_c": ("1288023.m4a", 258836409, "Aurelijus Narbutas", BY4), "frog_d": ("1288024.m4a", 258836409, "Aurelijus Narbutas", BY4),
}


def path(name):
    return FOLDER / f"{name}.wav"


def credit(name):
    """Who made a recording, where it is and what one may do with it."""
    if name in FIELD:
        item, _, author, title, *_ = FIELD[name]
        return dict(title=title, author=author, address=f"https://archive.org/details/{item}", licence=BY3[0], licence_address=BY3[1])
    _, seen, author, licence = ANIMALS[name]
    return dict(title=f"iNaturalist observation {seen}", author=author, address=f"{NATURE}{seen}", licence=licence[0], licence_address=licence[1])


def fetch(name):
    """One recording, cut to the part that is wanted, as 48 kHz wav."""
    if name in FIELD:
        item, file, _, _, skip, take = FIELD[name]
        address = f"https://archive.org/download/{item}/{file}"
    else:
        address, skip, take = f"https://static.inaturalist.org/sounds/{ANIMALS[name][0]}", 0, 240
    whole = FOLDER / f"{name}.download"
    # A server that goes to sleep is asked again, from where it stopped.
    subprocess.run(["curl", "-sSfL", "--retry", "5", "--retry-all-errors", "-C", "-", "--speed-limit", "20000", "--speed-time", "20", "-o", str(whole), address], check=True, timeout=900)
    half = path(name).with_suffix(".part.wav")
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-threads", "2", "-ss", str(skip), "-t", str(take), "-i", str(whole), "-ar", "48000", "-c:a", "pcm_s16le", str(half)],
                   check=True, stdin=subprocess.DEVNULL)
    half.rename(path(name))
    whole.unlink()


def main():
    FOLDER.mkdir(parents=True, exist_ok=True)
    missing = [n for n in [*FIELD, *ANIMALS] if not path(n).exists()]
    failed = []
    with futures.ThreadPoolExecutor(5) as pool:
        for job, name in {pool.submit(fetch, n): n for n in missing}.items():
            error = job.exception()
            print("FAILED" if error else "fetched", name, error or "", flush=True)
            if error:
                failed.append(name)
    return f"not fetched: {failed}" if failed else 0


if __name__ == "__main__":
    sys.exit(main())
