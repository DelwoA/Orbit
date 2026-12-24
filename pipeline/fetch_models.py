"""Download the CC-BY models from Objaverse 1.0 into data/raw/glb and write their credits.

Every model keeps its author's licence. CREDITS.md is generated from the same metadata.
"""
import concurrent.futures as cf
import gzip
import json
import urllib.request

from config import RAW, ROOT

BASE = "https://huggingface.co/datasets/allenai/objaverse/resolve/main/"
MODELS = {
    "tuktuk": "22f4f16b", "pulsar": "36d04d99", "lorry": "3c15fa10", "bus": "14fe03d7", "van": "5c0007c0",
    "corolla_e80": "2b30faa6", "corolla_e70": "c4d66d21", "micra": "66aa00a8", "tucson": "7674a3bd",
    "sportage": "f15205a4", "chr": "312877a5", "sedan": "87208c27", "wagon": "02a509ba", "vespa": "d8d0022e",
    "coconut": "2b959f88", "coconut_small": "26e787f2", "banana": "85695b82", "banana_b": "7186ebfc", "banyan": "2a0dbcdf",
}
LICENCES = {"by": "CC BY 4.0", "by-sa": "CC BY-SA 4.0", "cc0": "CC0 1.0"}


def get(path):
    return urllib.request.urlopen(BASE + path, timeout=180).read()


def main():
    out = RAW / "glb"
    out.mkdir(parents=True, exist_ok=True)
    paths = json.loads(gzip.decompress(get("object-paths.json.gz")))
    uids = {name: next(u for u in paths if u.startswith(p)) for name, p in MODELS.items()}

    def fetch(item):
        name, uid = item
        folder = paths[uid].split("/")[1]
        meta = json.loads(gzip.decompress(get(f"metadata/{folder}.json.gz")))[uid]
        if meta["license"] not in LICENCES:
            raise ValueError(f"{name}: licence {meta['license']} does not allow this use")
        if not (out / f"{name}.glb").exists():
            (out / f"{name}.glb").write_bytes(get(paths[uid]))
        return name, dict(title=meta["name"].strip(" -"), author=meta["user"]["displayName"] or meta["user"]["username"],
                          licence=LICENCES[meta["license"]], url=meta["viewerUrl"])

    with cf.ThreadPoolExecutor(6) as pool:
        credits = dict(pool.map(fetch, uids.items()))
    json.dump(credits, open(ROOT / "pipeline" / "model_credits.json", "w"), indent=1, ensure_ascii=False)
    for name, c in credits.items():
        print(name, "|", c["title"], "|", c["author"], "|", c["licence"])


if __name__ == "__main__":
    main()
