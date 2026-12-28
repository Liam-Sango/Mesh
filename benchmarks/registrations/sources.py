"""Resolve the native oracle targets used for isolated measurements."""
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
MANIFEST = HERE / "sources.list"


def oracle_counts():
    """Reviewed numbers of distinct prepared oracle shapes, grouped by pin."""
    from inventory.catalogue import read_json, require

    counts = read_json(HERE / "oracle_counts.json")
    require(all(type(n) is int and n > 0 for n in counts.values()), "invalid oracle counts")
    return counts


def complete_coverage(records):
    """Grid levels are validated separately. Never trade cases between pins."""
    actual = {pin: sum(len(group["observations"]) for name, group in row["sources"].items()
                       if name != row["design"]["grid"]) for pin, row in records.items()}
    return actual == oracle_counts()


def oracle_sources():
    inventory = json.loads((HERE.parent / "inventory/registrations.json").read_text(encoding="utf-8"))
    for name in sorted({r["contract_evidence"]["ctest"] for r in inventory}):
        if name == "registry_examples":
            yield "tests/harness/corpus.c"
        else:
            paths = list(ROOT.glob(f"tests/*/{name}.c"))
            if len(paths) != 1:
                raise ValueError(f"Ambiguous or missing fixture for {name}")
            yield paths[0].relative_to(ROOT).as_posix()


def check_sources():
    if MANIFEST.read_text(encoding="utf-8").splitlines() != list(oracle_sources()):
        raise ValueError("Update the oracle build list with benchmarks/registrations/sources.py")


if __name__ == "__main__":
    MANIFEST.write_text("".join(f"{path}\n" for path in oracle_sources()), encoding="utf-8")
