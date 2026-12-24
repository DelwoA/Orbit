"""The small update from one version of the game file to the next: only what changed.

    python small_update.py <old Orbit.pck> <new Orbit.pck> <folder>

Writes new.bin with the changed bytes, and pieces.txt, which says how to put the new file together: "old" or "new", where the piece starts in the
old file or in new.bin, and its length. install.sh does that on the player's Mac.
"""

import mmap
import struct
import sys
from pathlib import Path

HEADER = 112


def pieces_of(pck: mmap.mmap) -> dict[tuple[bytes, int], tuple[int, int]]:
    """Where each part of a Godot game file starts and ends, by MD5 and size. A part reaches to the start of the next, so it includes the padding."""
    magic, version, *_, flags, base, index = struct.unpack_from("<4s5I2Q", pck, 0)
    assert magic == b"GDPC" and version == 4 and flags == 2 and base == HEADER, "Godot has changed the format of its game file"
    count, at = struct.unpack_from("<I", pck, index)[0], index + 4
    parts = []
    for _ in range(count):
        at += 4 + struct.unpack_from("<I", pck, at)[0]
        start, size, md5 = struct.unpack_from("<2Q16s", pck, at)
        parts.append((base + start, size, md5))
        at += 36
    parts.sort()
    ends = [start for start, _, _ in parts[1:]] + [index]
    return {(md5, size): (start, end) for (start, size, md5), end in zip(parts, ends)}


def open_file(path: Path) -> mmap.mmap:
    with path.open("rb") as f:
        return mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)


def main(old_path: Path, new_path: Path, folder: Path) -> None:
    old, new = open_file(old_path), open_file(new_path)
    known = pieces_of(old)
    plan: list[list] = []                                     # [from, start, length]
    written = at = 0
    with (folder / "new.bin").open("wb") as out:

        def add(kind: str, start: int, length: int) -> None:
            if plan and plan[-1][0] == kind and plan[-1][1] + plan[-1][2] == start:
                plan[-1][2] += length
            elif length:
                plan.append([kind, start, length])

        def add_new(end: int) -> None:
            nonlocal written
            out.write(new[at:end])
            add("new", written, end - at)
            written += end - at

        for key, (start, end) in sorted(pieces_of(new).items(), key=lambda part: part[1]):
            add_new(start)
            was, was_end = known.get(key, (0, 0))
            if was_end - was == end - start and old[was:was_end] == new[start:end]:
                add("old", was, end - start)
            else:
                at = start
                add_new(end)
            at = end
        add_new(len(new))
    (folder / "pieces.txt").write_text("".join(f"{kind} {start} {length}\n" for kind, start, length in plan))


if __name__ == "__main__":
    main(*map(Path, sys.argv[1:4]))
