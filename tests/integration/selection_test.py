"""Verify that the live CTest graph and Make's selection table agree."""

import json
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from mesh_test_inventory import example_inventory, inventory


def verify(graph, build_examples):
    programs, owners = inventory()
    labels = {test["name"]: set(prop["value"]) for test in graph["tests"]
              for prop in test["properties"] if prop["name"] == "LABELS"}
    for name, path in programs.items():
        if path.split("/")[0] not in labels.get(name, set()):
            raise ValueError(f"Missing CTest suite for {name}")
        if ("core" in owners[name]) != ("core" in labels[name]):
            raise ValueError(f"Core selection mismatch for {name}")
    if build_examples:
        for name, (_, ids) in example_inventory().items():
            if not {"examples", "integration"} <= labels.get(name, set()):
                raise ValueError(f"Missing CTest labels for {name}")
            owners[name] = ids
    for ident in sorted(set.union(*owners.values()) - {"core"}):
        expected = {name for name, ids in owners.items() if ident in ids}
        expected.add(f"corpus_{ident}")
        selected = {name for name, ids in labels.items() if ident in ids}
        if expected != selected:
            raise ValueError(f"{ident} selection mismatch: {sorted(expected ^ selected)}")
    print(f"Verified all specialist selections across {len(owners)} programs")


if __name__ == "__main__":
    command = [sys.argv[1], "--show-only=json-v1"]
    if len(sys.argv) > 2 and sys.argv[2]:
        command.extend(["-C", sys.argv[2]])
    verify(json.loads(subprocess.check_output(command)), len(sys.argv) < 4 or sys.argv[3] == "1")
