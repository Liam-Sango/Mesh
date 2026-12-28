"""Resolve the native oracle targets used for isolated measurements."""
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
MANIFEST = HERE / "sources.list"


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
