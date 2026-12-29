"""Check the public client inventory and generate the task index."""
import argparse
from collections import defaultdict
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
DIR = ROOT / "examples"


def catalogue():
    """Return build inputs in reading order and the reverse specialist index."""
    families = {entry["id"] for entry in json.loads((ROOT / "tools/specialists.json").read_text(encoding="utf-8"))}
    names, programs, by_id = set(), {}, defaultdict(list)
    sections, previous = set(), None
    for line in (DIR / "catalogue.tsv").read_text(encoding="utf-8").splitlines():
        if line.startswith("#"):
            continue
        path, owners, title, check = line.split("\t")
        group = path.partition("/")[0]
        if group != previous:
            if group in sections:
                raise ValueError(f"Keep {group} together in the catalogue")
            sections.add(group)
            previous = group
        name = Path(path).stem
        ids = owners.split(",") if owners != "-" else []
        if (not re.fullmatch(r"[a-z][a-z0-9_]*/[a-z][a-z0-9_]*\.c", path) or name in names
                or len(ids) != len(set(ids)) or set(ids) - families or not title or not check
                or "|" in title + check or ";" in line):
            raise ValueError(f"Invalid or duplicate client entry: {line}")
        names.add(name)
        programs[path] = (ids, title, check)
        for owner in ids:
            by_id[owner].append((path, title))
    paths = {p.relative_to(DIR).as_posix() for p in [*DIR.glob("*.c"), *DIR.glob("*/*.c")]}
    delta = paths ^ (programs.keys() | {"integration/vector_adapter.c"})
    if delta or by_id.keys() != families:
        raise ValueError(f"Unmatched example files {sorted(delta)}, missing IDs {sorted(families - by_id.keys())}")
    for path in paths | {"common/example.h", "integration/vector_adapter.h"}:
        source = (DIR / path).read_text(encoding="utf-8")
        if re.search(r'#\s*include\s*["<][^"<>]*(?:internal|tests|benchmarks|src)/', source):
            raise ValueError(f"Non-public dependency in {path}")
        if path in programs and not re.search(r"\bint\s+main\(void\)", source):
            raise ValueError(f"Missing standalone entry point in {path}")
    return programs, by_id


def index(programs, by_id):
    lines = ["# Runnable C examples", "",
             f"These {len(programs)} programs cover {len(by_id)} specialist families. "
             "Each uses the public API and verifies an answer or a resource contract. "
             "Multiple IDs can denote a pipeline or a comparison on common data. "
             "The source shows which handles pass directly between operations.", "",
             "Start with the [build instructions](../../examples/README.md) or "
             "the [guided calculations](index.md). To build just one program from "
             "the source root, remove the final `.c` from its path and prefix it "
             "with `build/make/`. Run the field workflow with these commands.", "",
             "```sh", "make -j1 build/make/examples/workflows/large_field",
             "./build/make/examples/workflows/large_field", "```"]
    previous = None
    for path, (ids, title, check) in programs.items():
        group = path.split("/")[0]
        if group != previous:
            lines.extend(["", "## " + group.replace("_", " ").capitalize(), "",
                          "| Calculation and source | Specialists | Independent check |", "| --- | --- | --- |"])
            previous = group
        links = ", ".join(f"[{owner}](../specialists/{owner}.md)" for owner in ids)
        lines.append(f"| [{title}](../../examples/{path}) | {links or 'Host extension'} | {check} |")
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    clients, coverage = catalogue()
    page = ROOT / "docs/tutorials/examples.md"
    expected = index(clients, coverage)
    if args.check:
        if page.read_text(encoding="utf-8") != expected:
            parser.error("Refresh the index with python3 tools/mesh_examples.py")
    else:
        page.write_text(expected, encoding="utf-8")
    print(f"{len(clients)} runnable examples covering {len(coverage)} specialists")
