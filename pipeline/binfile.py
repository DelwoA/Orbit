"""The binary file format the game reads: named arrays in one deflated block."""
import json
import struct
import zlib

import numpy as np


def write_arrays(path, arrays):
    """Layout: [raw size][zlib data], which unpacks to [header size][json header][data]."""
    header, blobs, at = {}, [], 0
    for name, a in arrays.items():
        a = np.ascontiguousarray(a)
        blob = a.tobytes()
        header[name] = dict(type=str(a.dtype), shape=list(a.shape), at=at, size=len(blob))
        blobs.append(blob)
        at += len(blob)
    head = json.dumps(header, separators=(",", ":")).encode()
    body = struct.pack("<I", len(head)) + head + b"".join(blobs)
    path.write_bytes(struct.pack("<I", len(body)) + zlib.compress(body, 7))
