"""Imports the sounds of data/work/unreal/sound as /Game/Sound/<name>. Run it with Scripts/python.sh sound.py [words]. Before it: pipeline/unreal/sound.py.

The game finds them by name and puts StepGrass0, StepGrass1 and so on together, so there are no cues: see Source/OrbitSound. Words pick sounds whose
name holds one of them; without words all that have changed are imported, and those that no longer exist are deleted.
"""
import json
import sys

import unreal

import orbit_content as oc

FOLDER = "Sound"
SOURCE = oc.WORK / "sound"
FACTS = json.loads((SOURCE / "sound.json").read_text())


def bring(name, facts):
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = str(SOURCE / "waves" / f"{name}.wav"), f"/Game/{FOLDER}", name
    task.automated, task.replace_existing, task.save = True, True, False
    task.factory = unreal.SoundFactory()
    task.factory.set_editor_property("auto_create_cue", False)
    oc.tools.import_asset_tasks([task])
    wave = oc.assets.load_asset(f"/Game/{FOLDER}/{name}")
    if not wave:
        return None
    wave.set_editor_property("looping", facts["loop"])
    # About a tenth of the size. Long layers are read from the disk while they play.
    wave.set_editor_property("sound_asset_compression_type", unreal.SoundAssetCompressionType.BINK_AUDIO)
    wave.set_editor_property("compression_quality", 40 if facts["loop"] else 55)
    # Nothing of a layer that is not heard at the moment has to run; when it comes back it starts anywhere.
    wave.set_editor_property("virtualization_mode", unreal.VirtualizationMode.DISABLED)
    return wave


def run(words):
    todo = [n for n in sorted(FACTS) if not words or any(w.lower() in n.lower() for w in words)]
    failed, same = [], 0
    for name in todo:
        file = SOURCE / "waves" / f"{name}.wav"
        if not words and oc.unchanged(f"/Game/{FOLDER}/{name}", file):
            same += 1
            continue
        wave = bring(name, FACTS[name])
        if wave:
            oc.made_from(wave, file)
        if not wave or not oc.assets.save_loaded_asset(wave):
            failed.append(name)
    gone = []
    if not words:
        gone = [str(p) for p in oc.assets.list_assets(f"/Game/{FOLDER}", recursive=False) if str(p).rsplit(".", 1)[-1] not in FACTS]
        for path in gone:
            oc.assets.delete_asset(path)
    unreal.log(f"{FOLDER}: {len(todo) - len(failed) - same} of {len(todo)} sounds imported, {same} had not changed, {len(gone)} deleted")
    if failed:
        raise RuntimeError(f"not imported: {failed}")


run(sys.argv[1:])
