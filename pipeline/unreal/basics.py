"""Simple models that several parts of the Unreal game need. Writes data/work/unreal/basics/*.glb. Run: uv run python unreal/basics.py"""
import json
import math
import struct
from pathlib import Path

import numpy as np

OUT = Path(__file__).resolve().parents[2] / "data" / "work" / "unreal" / "basics"


def save(name, slot, v, n, f, uv=None):
    """A .glb with one material. v and n: points and normals in metres, y up. f: triangles, counter clockwise from outside. uv: v runs down."""
    v, n, f = np.asarray(v, "<f4"), np.asarray(n, "<f4"), np.asarray(f, "<u4")
    uv = np.zeros((len(v), 2), "<f4") if uv is None else np.asarray(uv, "<f4")
    body = v.tobytes() + n.tobytes() + f.tobytes() + uv.tobytes()
    views = [dict(buffer=0, byteOffset=0, byteLength=v.nbytes), dict(buffer=0, byteOffset=v.nbytes, byteLength=n.nbytes),
             dict(buffer=0, byteOffset=v.nbytes + n.nbytes, byteLength=f.nbytes), dict(buffer=0, byteOffset=v.nbytes + n.nbytes + f.nbytes, byteLength=uv.nbytes)]
    head = dict(asset=dict(version="2.0"), scene=0, scenes=[dict(nodes=[0])], nodes=[dict(name=name, mesh=0)], materials=[dict(name=slot)],
                meshes=[dict(primitives=[dict(attributes=dict(POSITION=0, NORMAL=1, TEXCOORD_0=3), indices=2, material=0)])],
                accessors=[dict(bufferView=0, componentType=5126, count=len(v), type="VEC3", min=v.min(0).tolist(), max=v.max(0).tolist()),
                           dict(bufferView=1, componentType=5126, count=len(n), type="VEC3"),
                           dict(bufferView=2, componentType=5125, count=f.size, type="SCALAR"),
                           dict(bufferView=3, componentType=5126, count=len(uv), type="VEC2")],
                bufferViews=views, buffers=[dict(byteLength=len(body))])
    text = json.dumps(head).encode()
    text += b" " * (-len(text) % 4)
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / f"{name}.glb").write_bytes(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(text) + 8 + len(body)) + struct.pack("<II", len(text), 0x4E4F534A) + text
                                      + struct.pack("<II", len(body), 0x004E4942) + body)


def line(sides=6):
    """A rod from x 0 to 1 with a radius of 1, open at both ends: wires are chains of them, pulled long and thin."""
    v, n, f = [], [], []
    for k in range(sides):
        a = math.tau * k / sides
        for x in (0, 1):
            v.append((x, math.cos(a), math.sin(a)))
            n.append((0, math.cos(a), math.sin(a)))
        i, j = 2 * k, 2 * ((k + 1) % sides)
        f += [(i, j, i + 1), (i + 1, j, j + 1)]
    v, f = np.array(v, float), np.array(f)
    # Outside is where the cross product and the normal agree.
    out = np.einsum("ij,ij->i", np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]]), np.array(n)[f[:, 0]])
    assert (out > 0).all() or (out < 0).all()
    return v, n, f if (out > 0).all() else f[:, ::-1]


def board():
    """A board 1 wide and 1 high whose front (z 0) looks along +z and whose back lies at z -1. Its picture is on both, and runs out over the edges."""
    v, n, f, uv = [], [], [], []
    for normal, corners in (((0, 0, 1), ((-0.5, 0, 0), (0.5, 0, 0), (0.5, 1, 0), (-0.5, 1, 0))), ((0, 0, -1), ((0.5, 0, -1), (-0.5, 0, -1), (-0.5, 1, -1), (0.5, 1, -1))),
                            ((1, 0, 0), ((0.5, 0, 0), (0.5, 0, -1), (0.5, 1, -1), (0.5, 1, 0))), ((-1, 0, 0), ((-0.5, 0, -1), (-0.5, 0, 0), (-0.5, 1, 0), (-0.5, 1, -1))),
                            ((0, 1, 0), ((-0.5, 1, 0), (0.5, 1, 0), (0.5, 1, -1), (-0.5, 1, -1))), ((0, -1, 0), ((-0.5, 0, -1), (0.5, 0, -1), (0.5, 0, 0), (-0.5, 0, 0)))):
        k = len(v)
        v += corners
        n += [normal] * 4
        uv += [(0.5 - x if normal[2] < 0 else x + 0.5, 1 - y) for x, y, _ in corners]
        f += [(k, k + 1, k + 2), (k, k + 2, k + 3)]
    return v, n, f, uv


if __name__ == "__main__":
    save("Line", "wire", *line())
    save("Board", "sign", *board())
    print(sorted(p.name for p in OUT.glob("*.glb")))
