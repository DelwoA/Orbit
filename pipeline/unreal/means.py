"""Mean roughness of every surface, for the material of the modelled parts. Writes data/work/unreal/means.json. Run: uv run python unreal/means.py"""
import json
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]

if __name__ == "__main__":
    means = {}
    for folder in (ROOT / "game" / "assets" / "textures", ROOT / "data" / "work" / "unreal" / "textures"):
        for file in sorted(folder.glob("*/arm.jpg")):
            means[file.parent.name] = round(float(np.asarray(Image.open(file).resize((256, 256), Image.BOX).convert("RGB"))[..., 1].mean() / 255), 3)
    (ROOT / "data" / "work" / "unreal" / "means.json").write_text(json.dumps(means, indent=1))
    print(means)
