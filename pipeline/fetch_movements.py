"""Download motion capture for fighting, falling, climbing and getting up into data/raw/movements (about 85 MB).

Needs Node: the Mesh2Motion files are packed, and gltf-transform unpacks them.
"""
import concurrent.futures as cf
import io
import json
import subprocess
import urllib.request
import zipfile
from pathlib import Path

from config import RAW

OUT = RAW / "movements"
CMU = "https://raw.githubusercontent.com/una-dinosauria/cmu-mocap/master/data/{:03d}/{}.bvh"
ACCAD = "https://accad.osu.edu/sites/accad.osu.edu/files/{}_bvh.zip"
MESH = "https://raw.githubusercontent.com/Mesh2Motion/mesh2motion-app/main/static/assets/human/animations/{}.glb"
CMU_FILES, ACCAD_FILES, MESH_FILES = range(3)            # the numbers used in movements.json


def get(url):
    return urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "asset-tool/1.0"}), timeout=120).read()


def cmu(name):
    path = OUT / "cmu" / f"{name}.bvh"
    if not path.exists():
        path.write_bytes(get(CMU.format(int(name.split("_")[0]), name)))


def accad(who):
    if (OUT / "accad" / f"{who}_A1_Stand.bvh").exists():
        return
    with zipfile.ZipFile(io.BytesIO(get(ACCAD.format(who)))) as z:
        for item in z.infolist():
            name = Path(item.filename).name               # never the folders written in the archive
            if name.endswith(".bvh"):
                (OUT / "accad" / name).write_bytes(z.read(item))


def mesh(name):
    path, packed = OUT / "mesh2motion" / f"{name}.glb", OUT / "mesh2motion/packed" / f"{name}.glb"
    if not path.exists():
        packed.write_bytes(get(MESH.format(name)))
        subprocess.run(["npx", "--yes", "@gltf-transform/cli@4", "copy", packed, path], check=True, capture_output=True)


if __name__ == "__main__":
    for folder in ("cmu", "accad", "mesh2motion/packed"):
        (OUT / folder).mkdir(parents=True, exist_ok=True)
    wanted = {CMU_FILES: set(), ACCAD_FILES: set(), MESH_FILES: set()}
    for spec in json.loads((Path(__file__).parent / "movements.json").read_text()).values():
        wanted[spec[0]].add(spec[1])
    with cf.ThreadPoolExecutor(4) as pool:
        list(pool.map(cmu, sorted(wanted[CMU_FILES])))
        list(pool.map(accad, sorted({name.split("_")[0] for name in wanted[ACCAD_FILES]})))
    for name in sorted(wanted[MESH_FILES]):               # one at a time: each one starts Node
        mesh(name)
    print({k: len(v) for k, v in wanted.items()})
