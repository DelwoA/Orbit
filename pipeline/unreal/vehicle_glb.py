"""Triangles in a finished glb must be wound the way their normals point. Some sources disagree with themselves, and Unreal goes by the winding.

Usage: python pipeline/unreal/vehicle_glb.py <file.glb> ...
"""
import json
import struct
import sys

import numpy as np

TYPES = {5126: "<f4", 5125: "<u4", 5123: "<u2"}


def turn_to_normals(path):
    """Swap two corners of every triangle that faces away from its own normals. Returns how many there were."""
    data = bytearray(open(path, "rb").read())
    size = struct.unpack_from("<I", data, 12)[0]
    head, start = json.loads(data[20:20 + size]), 28 + size

    def read(k, columns):
        a = head["accessors"][k]
        at = start + head["bufferViews"][a["bufferView"]].get("byteOffset", 0) + a.get("byteOffset", 0)
        return np.frombuffer(data, TYPES[a["componentType"]], a["count"] * columns, at).reshape(-1, columns)
    turned = 0
    for mesh in head["meshes"]:
        for p in mesh["primitives"]:
            v, n, i = read(p["attributes"]["POSITION"], 3), read(p["attributes"]["NORMAL"], 3), read(p["indices"], 1).reshape(-1, 3)
            t = v[i]
            face = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
            away = np.einsum("ij,ij->i", face, n[i].mean(1)) < -0.2 * np.linalg.norm(face, axis=1)
            i[away] = i[away][:, [0, 2, 1]]                 # writes into data
            turned += int(away.sum())
    if turned:
        open(path, "wb").write(data)
    return turned


if __name__ == "__main__":
    for file in sys.argv[1:]:
        print(file, turn_to_normals(file), "triangles turned")
