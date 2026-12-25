"""Writes the table of a release: what it needs, and for each file of the app its SHA-256 and where it is in the zip.

    python3 -I table.py <Orbit-0.4.0-macOS-arm64.zip> <version> <oldest macOS> <chips it does not run on, with commas between them>

The updater inside installed copies reads it (OrbitUpdate/Helper/Updater.mm), so its form must stay as it is. release.sh and the tests use this file."""
import hashlib, json, stat, sys, zipfile

APP = "Orbit/Orbit.app/"


def table(path: str, version: str, macos: str, not_on: list[str]) -> dict:
    files = []
    with zipfile.ZipFile(path) as z:
        entries = sorted(z.infolist(), key=lambda e: e.header_offset)
        ends = [e.header_offset for e in entries[1:]] + [z.start_dir]
        for entry, end in zip(entries, ends):
            kind = stat.S_IFMT(entry.external_attr >> 16)
            if entry.is_dir() or kind == stat.S_IFLNK or not entry.filename.startswith(APP):
                continue
            if kind != stat.S_IFREG:
                sys.exit(f"{entry.filename} is no plain file")
            with z.open(entry) as f:
                digest = hashlib.file_digest(f, "sha256").hexdigest() if hasattr(hashlib, "file_digest") else hashlib.sha256(f.read()).hexdigest()
            files.append({"path": entry.filename, "size": entry.file_size, "sha256": digest, "at": entry.header_offset, "packed": end - entry.header_offset})
    return {"version": version, "macos": macos, "not_on": not_on, "unpacked": sum(f["size"] for f in files), "files": files}


if __name__ == "__main__":
    source, version, macos, chips = sys.argv[1:]
    t = table(source, version, macos, [c for c in chips.split(",") if c])
    # One line for each file, so that two versions can be compared by eye.
    head = json.dumps({k: v for k, v in t.items() if k != "files"})[:-1]
    print(head + ', "files": [\n' + ",\n".join(json.dumps(f) for f in t["files"]) + "\n]}")
