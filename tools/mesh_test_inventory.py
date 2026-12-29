"""Select C test programs and enforce the reviewed minimum mathematical evidence."""

import argparse
import json
from pathlib import Path
import re

from mesh_examples import catalogue

ROOT = Path(__file__).resolve().parents[1]
TESTS = ROOT / "tests"
HARNESS = TESTS / "harness"


def records(path):
    for line in path.read_text(encoding="utf-8").splitlines():
        if line and not line.startswith("#"):
            yield line.split("\t")


def inventory():
    ids = set(re.findall(r'^CASE\("(S\d+)"', (TESTS / "fixtures/specialists.def").read_text(), re.M))
    entries = json.loads((ROOT / "tools/specialists.json").read_text(encoding="utf-8"))
    if ids != {entry["id"] for entry in entries}:
        raise ValueError("Catalogue and contract selectors differ")
    sources = list(TESTS.glob("*/*_test.c"))
    programs = {p.stem: p.relative_to(TESTS).with_suffix("").as_posix() for p in sources}
    if len(programs) != len(sources):
        raise ValueError("Test program names must be unique across suites")
    labels = {}
    for name, owners in records(HARNESS / "suites.tsv"):
        selected = owners.split()
        if (name not in programs or name in labels or not selected or
                len(set(selected)) != len(selected) or set(selected) - ids - {"core"}):
            raise ValueError(f"Invalid suite assignment: {name} {owners}")
        labels[name] = set(selected)
    missing = ids - set().union(*labels.values())
    if missing or set(programs) - labels.keys():
        raise ValueError(f"Unassigned IDs {sorted(missing)} or tests {sorted(programs.keys() - labels.keys())}")
    for entry in entries:
        if entry["id"] not in labels.get(Path(entry["test"]).stem, set()):
            raise ValueError(f"Missing catalogue test for {entry['id']}")
    return programs, labels


def example_inventory():
    # Keep clients separate from the native tests required for oracle evidence.
    clients, _ = catalogue()
    return {f"example_{Path(source).stem}": (source[:-2], set(ids))
            for source, (ids, _, _) in clients.items()}


def check_evidence(registry, names, replays, receipts, log):
    # Every exact call and oracle must be reachable by selecting its owner.
    # Registry examples are checked separately, once per published reference.
    _, labels = inventory()
    for row in [*replays, *receipts]:
        owner = registry[row["pin"]]["specialist"]
        test = names[row["test"]]
        if owner != "core" and test != "registry_examples" and owner not in labels.get(test, set()):
            raise ValueError(f"{test} must be selected for {owner} ({row['pin']})")
    # Documentation examples are useful compatibility checks, but each
    # observed combination must also have a standalone mathematical oracle.
    def signature(row):
        return row["pin"], row["inputs"], row["domain"]

    native = {signature(row) for row in receipts if names[row["test"]] != "registry_examples"}
    missing = {signature(row) for row in replays} - native
    if missing:
        raise ValueError(f"Signatures without native mathematical checks: {sorted(missing)}")
    print(f"Verified independent native checks for {len(native)} signatures.")
    actual = {}
    for row in receipts:
        pin = row["pin"]
        key = (registry[pin]["specialist"], pin, row["inputs"], row["domain"], row["case"])
        actual[key] = max(actual.get(key, 0), int(row["checks"]))
    baseline = {}
    for *fields, count in records(HARNESS / "baseline.tsv"):
        key = tuple(fields)
        if key in baseline or int(count) < 1:
            raise ValueError(f"Invalid baseline case {fields}")
        baseline[key] = int(count)
    if len(baseline) < 870:
        raise ValueError("Incomplete 8da0dcd test baseline")
    # Read target width from the native test, never from the Python host.
    # These two larger examples are compiled only when size_t exceeds 32 bits.
    widths = [bits for test, bits in re.findall(r"(?m)^(\d+): mesh_size_bits=(\d+)$", log)
              if names.get(test) == "registry_test"]
    if widths == ["32"]:
        del baseline["S76", "S76.tree.evaluate.v1", "4,4", "4", "repeated-roots"]
        del baseline["S77", "S77.series.reciprocal.v1", "4", "4", "prefix-series"]
    for key, minimum in baseline.items():
        if actual.get(key, 0) < minimum:
            raise ValueError(f"Missing or reduced oracle {key}: {actual.get(key, 0)} < {minimum}")
    print(f"Preserved {len(baseline)} baseline cases and checked their specialist selections.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--select", metavar="ID")
    args = parser.parse_args()
    programs, labels = inventory()
    if args.select is not None:
        if not re.fullmatch(r"S[0-9]+", args.select):
            parser.error("use a specialist ID such as S97")
        matches = ["tests/" + programs[key] for key, ids in labels.items() if args.select in ids]
        if not matches:
            parser.error(f"unknown specialist {args.select}")
        matches.extend("examples/" + path for path, ids in example_inventory().values() if args.select in ids)
        print(" ".join(matches))
    else:
        print(f"Checked {len(labels)} test assignments")


if __name__ == "__main__":
    main()
