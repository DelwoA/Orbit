"""Keep finished pipeline stages on disk, so a rebuild only repeats what changed."""
import hashlib
import inspect
import pickle

from config import WORK

FOLDER = WORK / "cache"


def stage(name, modules, build, files=()):
    """Return build(), or its saved result when the source of `modules` has not changed.

    A stage must list every module it depends on, including the ones earlier stages used, and every data file it reads.
    """
    digest = hashlib.sha1("".join([inspect.getsource(m) for m in modules] + [f.read_text() for f in files]).encode()).hexdigest()[:12]
    path = FOLDER / f"{name}_{digest}.pkl"
    if path.exists():
        return pickle.loads(path.read_bytes())
    result = build()
    path.parent.mkdir(parents=True, exist_ok=True)
    for old in path.parent.glob(f"{name}_*.pkl"):
        old.unlink()
    path.write_bytes(pickle.dumps(result, protocol=5))
    return result
