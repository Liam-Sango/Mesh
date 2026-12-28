"""Check the source manifest and specialist index without compiling the library."""

from pathlib import Path
import re
from mesh_inventory import catalogue_entries, synchronize

ROOT = Path(__file__).resolve().parents[1]


def check_layout():
    src = ROOT / "src"
    manifest = (ROOT / "cmake/library.sources").read_text(encoding="utf-8").splitlines()
    files = {p.relative_to(ROOT).as_posix() for p in src.rglob("*.c")}
    if len(manifest) != len(set(manifest)) or set(manifest) != files:
        raise ValueError(f"Duplicate or missing library sources: {sorted(set(manifest) ^ files)}")
    include = ROOT / "include"
    private = include / "internal"
    public = include / "mesh"
    for path in src.rglob("*"):
        if path.is_file() and path.suffix != ".c":
            raise ValueError(f"Only C implementations belong in src: {path}")
    for path in include.rglob("*"):
        if not path.is_file():
            continue
        if path.suffix != ".h" or not {public, private}.intersection(path.parents):
            raise ValueError(f"Unexpected include file: {path}")
        if private in path.parents:
            module = path.parent.relative_to(private)
            if not module.parts or not (src / module).is_dir():
                raise ValueError(f"Private header has no corresponding source module: {path}")
        else:
            for name in re.findall(r'^\s*#\s*include\s*[<"]([^">]+)', path.read_text(encoding="utf-8"), re.M):
                if "internal" in Path(name).parts or (private / name).is_file():
                    raise ValueError(f"Public header {path} depends on {name}")
    for path in [*src.rglob("*.c"), *private.rglob("*.h"),
                 ROOT / "tests/harness/registration_checks.c"]:
        text = path.read_text(encoding="utf-8")
        if "specialists" in path.relative_to(ROOT).parts and re.search(
                r"\b(?:MESH_BENCH_RECOUNT|mesh_recount_\w+)\b", text):
            raise ValueError(f"Keep specialist observers in benchmarks/registrations/observers.inc: {path}")
        for name in re.findall(r'^\s*#\s*include\s*"([^"]+)"', text, re.M):
            if ".." in Path(name).parts or not (private / name).is_file():
                raise ValueError(f"Invalid private include in {path}: {name}")

    # The registry documents callable IDs. Each needs exactly one primary
    # source file and a working path to a representative test in the index.
    docs = ROOT / "docs"
    synchronize(check=True)
    inventory = {row["id"]: row for row in catalogue_entries()}
    expected = set(inventory)
    if expected != {p.stem for p in (docs / "specialists").glob("S*.md")}:
        raise ValueError("Specialist documentation and catalogue disagree")
    kernels = {}
    for path in (src / "specialists").glob("*/s[0-9]*_*.c"):
        key = path.name.split("_", 1)[0].upper()
        if key in kernels:
            raise ValueError(f"Duplicate specialist ID {key}: {path}")
        kernels[key] = path.relative_to(src / "specialists").as_posix()
    index = (docs / "development/coverage.md").read_text(encoding="utf-8")
    rows = re.findall(r"^\| \[(S\d+)\]\(\.\./specialists/\1\.md\) \| `([^`]+)` \| `([^`]+)`", index, re.M)
    if not expected or set(kernels) != expected or len(rows) != len(expected):
        raise ValueError("Specialist registry, implementation files and index must cover the same IDs")
    for key, source, test in rows:
        entry = inventory.get(key)
        if (not entry or entry['kernel'] != source or entry['test'] != test
                or kernels.pop(key, None) != source or not (ROOT / "tests" / test).is_file()):
            raise ValueError(f"Check the implementation and test listed for {key}")
    print(f"Checked {len(files)} library sources and {len(rows)} specialists")


if __name__ == "__main__":
    check_layout()
