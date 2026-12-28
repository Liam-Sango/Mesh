"""Verify that the live CTest graph and Make's selection table agree."""

import json
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from mesh_test_inventory import inventory


def verify(graph):
    programs, owners = inventory()
    labels = {test["name"]: set(prop["value"]) for test in graph["tests"]
              for prop in test["properties"] if prop["name"] == "LABELS"}
    for name, path in programs.items():
        if path.split("/")[0] not in labels.get(name, set()):
            raise ValueError(f"Missing CTest suite for {name}")
    for ident in sorted(set.union(*owners.values()) - {"core"}):
        expected = {name for name, ids in owners.items() if ident in ids}
        expected.add(f"corpus_{ident}")
        selected = {name for name, ids in labels.items() if ident in ids}
        if expected != selected:
            raise ValueError(f"{ident} selection mismatch: {sorted(expected ^ selected)}")
    print(f"Verified all specialist selections across {len(programs)} programs")


if __name__ == "__main__":
    command = [sys.argv[1], "--show-only=json-v1"]
    if len(sys.argv) > 2 and sys.argv[2]:
        command.extend(["-C", sys.argv[2]])
    verify(json.loads(subprocess.check_output(command)))
