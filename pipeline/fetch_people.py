"""Download the people, animals and movements from Microsoft Rocketbox into data/work/rocketbox (about 1.5 GB)."""
import concurrent.futures as cf
import json
import urllib.parse
import urllib.request

from config import WORK

TREE = "https://api.github.com/repos/microsoft/Microsoft-Rocketbox/git/trees/master?recursive=1"
FILES = "https://raw.githubusercontent.com/microsoft/Microsoft-Rocketbox/master/"
PEOPLE = ("Male_Adult_01 Male_Adult_02 Male_Adult_04 Male_Adult_08 Male_Adult_10 Male_Adult_11 Male_Adult_14 Male_Adult_15 Male_Adult_17 "
          "Business_Male_06 Business_Male_07 Female_Adult_02 Female_Adult_03 Female_Adult_05 Female_Adult_06 Female_Adult_08 "
          "Female_Adult_10 Female_Adult_14 Female_Adult_15 Medical_Female_01").split()
ANIMALS = ["Dog_Beagle_01", "Cow_Brown_01"]
MOVING = ("m_walk_neutral_01 m_walk_neutral_02 m_walk_cool_01 m_walk_stroll_01 m_run_neutral m_run_fast_01 "
          "f_walk_neutral_01 f_walk_neutral_02 f_walk_stroll_01 f_run_neutral "
          "m_walk_fast_01 m_walk_fast_02 m_run_neutral_01 m_run_slow_01 m_run_fast_02 m_run_start m_run_stop m_walk_start m_walk_stop m_walk_bruised "
          "f_run_fast_01 f_walk_fast_01").split()
STANDING = ("m_idle_neutral_01 m_idle_look_around_01 m_idle_neutral_04 m_sit_chair_idle_neutral_01 m_cell_phone_talk_01 "
            "m_gestic_talk_neutral_01 m_gestic_listen_neutral_01 m_cell_phone_textmessage f_idle_neutral_01 f_gestic_talk_neutral_01 "
            "f_cell_phone_textmessage f_sit_chair_idle_neutral_01 m_try_door_outwards m_idle_angry_01 m_idle_nervous_01 "
            "m_crouch_idle f_gestic_talk_angry_01 f_idle_angry_01 f_idle_nervous_01 f_crouch_idle").split()
FREE = ("m_sit_down_chair_left m_sit_down_chair_right m_sit_stand_up_chair_left m_sit_stand_up_chair_right "
        "m_gestic_talk_angry_01 m_gestic_talk_angry_02").split()


def wanted(paths):
    """The files this game uses, out of every path in the repository."""
    out = []
    for who in PEOPLE:
        out += [p for p in paths if p.startswith("Assets/Avatars/") and f"/{who}/" in p
                and (p.endswith(".tga") or p.endswith(".fbx") and "facial" not in p)]
    for kind in ANIMALS:
        out += [p for p in paths if p.startswith(f"Assets/Animals/{kind}/") and not p.endswith("png")]
    clips = [f"Assets/Animations/all_animations_max_motextr_xy/{n}.max.fbx" for n in MOVING]
    clips += [f"Assets/Animations/all_animations_max_motextr_static/{n}.max.fbx" for n in STANDING]
    clips += [f"Assets/Animations/all_animations_max_motextr_xyz/{n}.max.fbx" for n in FREE]
    missing = set(clips) - set(paths)
    if missing:
        raise SystemExit(f"Rocketbox no longer has these movements: {sorted(missing)}")
    return out + clips


def fetch(path):
    out = WORK / "rocketbox" / path.removeprefix("Assets/")
    if not out.exists():
        out.parent.mkdir(parents=True, exist_ok=True)
        half = out.with_name(out.name + ".part")
        urllib.request.urlretrieve(FILES + urllib.parse.quote(path), half)
        half.rename(out)
    return out.stat().st_size


if __name__ == "__main__":
    tree = json.load(urllib.request.urlopen(TREE, timeout=60))["tree"]
    files = wanted([t["path"] for t in tree if t["type"] == "blob"])
    with cf.ThreadPoolExecutor(8) as pool:
        print(len(files), "files,", sum(pool.map(fetch, files)) // 1_000_000, "MB")
