"""Check the source manifest and specialist index without compiling the library."""

import argparse
from pathlib import Path
import re
from mesh_inventory import catalogue_entries, synchronize

ROOT = Path(__file__).resolve().parents[1]


# This lexical check enforces the allocation boundary in project sources.
# It deliberately does not try to infer ownership through arbitrary callbacks.
NON_CODE = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', re.S)
RAW_STORAGE = re.compile(r'\b(?:malloc|calloc|realloc|free|aligned_alloc|alloca|strdup|strndup)\s*\('
                         r'|(?:\.|->)\s*alloc\s*\(')
POINTER_CAST = re.compile(r'\(\s*void\s*\*\s*\*\s*\)')
MEMORY_SITE = re.compile(
    r'\bmesh_(?:api_(?:alloc(?:_storage)?|free|new_value|(?:make_)?blob)|execution_(?:allocate|free)|'
    r'scope_(?:alloc|free)|[a-z0-9_]+_(?:new|retain|release|destroy)|native_tuple|num_clear|'
    r'plan_(?:free|retain|release)_[a-z_]+)\s*\(')
ALLOCATOR_FILES = {'src/api/context.c', 'src/core/core.c'}


def check_storage(name, text, report=False):
    # Keep line numbers stable for the optional review index.
    code = NON_CODE.sub(lambda match: ' ' + '\n' * match[0].count('\n'), text)
    for pattern, reason in ((POINTER_CAST, 'use mesh_api_alloc_storage for typed pointers'),
                            (RAW_STORAGE, 'allocate through the runtime allocator')):
        if pattern is RAW_STORAGE and name in ALLOCATOR_FILES:
            continue
        match = pattern.search(code)
        if match:
            line = code.count('\n', 0, match.start()) + 1
            raise ValueError(f'{name}:{line}: {reason}')
    if report:
        for line, source in enumerate(code.splitlines(), 1):
            if MEMORY_SITE.search(source) or RAW_STORAGE.search(source):
                print(f'{name}:{line}: {source.strip()}')


def check_layout(memory=False):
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
    for path in [*sorted(src.rglob("*.c")), *sorted(private.rglob("*.h")),
                 ROOT / "tests/harness/registration_checks.c"]:
        text = path.read_text(encoding="utf-8")
        if src in path.parents or private in path.parents:
            check_storage(path.relative_to(ROOT).as_posix(), text, memory)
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
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--memory', action='store_true', help='list storage and ownership primitives')
    check_layout(parser.parse_args().memory)
