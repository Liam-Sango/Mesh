"""Run checked three-point mathematical fixtures without qualifying timing."""

from collections import defaultdict
from hashlib import sha256
import json
import os
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "benchmarks"))
from inventory.catalogue import read_json, require, unique_object
from registrations.contracts import catalogue, check_reference
from registrations.report import GRIDS, SCALES, check_result_format
from reporting.evidence import native_environment


def check_grid(text, expected, designs):
    """Keep reference receipts separate from successful dispatch records."""
    calls = defaultdict(list)
    references = defaultdict(list)
    for line in text.splitlines():
        if line.startswith("mesh_functional "):
            _, pin, scale, operation, fmt, domain, guarantee, *operands = line.split()
            require(pin in expected, f"unexpected call {pin}")
            require(expected[pin]["operation"] == operation, f"{pin}: operation mismatch")
            precision = {"exact": "0", "enclosed": "1", "ieee64": "2"}
            require(guarantee == precision[expected[pin]["guarantee"]] and domain in tuple("012345678"),
                    f"{pin}: unexpected result metadata")
            check_result_format(pin, expected[pin]["output"], fmt, int(domain))
            require(len(operands) % 2 == 0 and operands[::2] == expected[pin]["inputs"] and
                    all(value in tuple("012345678") for value in operands[1::2]),
                    f"{pin}: incorrect ordered input metadata")
            calls[pin].append((scale, fmt, int(domain), int(guarantee), tuple(operands)))
        elif line.startswith("mesh_reference "):
            ref = json.loads(line.split(" ", 1)[1], object_pairs_hook=unique_object)
            pin = ref["pin"]
            require(pin in expected and ref["scale"] in SCALES, f"{pin}: unexpected reference")
            check_reference(pin, designs[pin], ref, SCALES)
            references[pin].append(ref["scale"])
    result = {}
    for pin in sorted(expected):
        require(tuple(references[pin]) == SCALES and tuple(row[0] for row in calls[pin]) == SCALES,
                f"{pin}: incomplete, duplicate or reordered grid")
        require(len({row[1:] for row in calls[pin]}) == 1, f"{pin}: inconsistent result metadata")
        _, fmt, domain, guarantee, operands = calls[pin][0]
        inputs = [{"format": name, "domain": int(value)}
                  for name, value in zip(operands[::2], operands[1::2], strict=True)]
        result[pin] = dict(designs[pin], inputs=inputs, format=fmt, domain=domain, guarantee=guarantee)
    return result


def run_grids(build, config):
    evidence = {name: sha256((build / name).read_bytes()).hexdigest()
                for name in ("input-coverage.json", "matrix.json", "memory-coverage.json")}
    inventory = read_json(build / "input-coverage.json")
    records = inventory["registrations"]
    designs = catalogue(records, GRIDS)
    require(all(row["status"] == "available" for row in records.values()),
            "Full functional grids require every registration on this target")
    # Prioritize grids that cover the most still-unobserved operand formats.
    # Only a successful mathematical comparison retires a coverage goal.
    pending = defaultdict(set)
    for pin, record in records.items():
        pending[designs[pin]["grid"]].update(record["inputs"])
    uncovered = set().union(*pending.values())
    results, order = {}, []
    while pending:
        grid = min(pending, key=lambda key: (-len(pending[key] & uncovered), key))
        del pending[grid]
        expected = {pin: row for pin, row in records.items() if designs[pin]["grid"] == grid}
        program = build / ("mesh_functional_" + grid + (".exe" if os.name == "nt" else ""))
        if not program.is_file():
            program = build / config / program.name
        # Discard all receipts on a nonzero exit. The fixture checks the
        # computed answer after the observer sees the successful call.
        process = subprocess.run([program], env=native_environment(), text=True,
                                 stdout=subprocess.PIPE, check=True)
        checked = check_grid(process.stdout, expected, designs)
        results.update(checked)
        observed = {arg["format"] for row in checked.values() for arg in row["inputs"]}
        order.append({"grid": grid, "new_operand_formats": sorted(observed & uncovered)})
        uncovered -= observed
        print(f"{grid}: verified {len(expected)} registrations", flush=True)
    require(not uncovered, f"Missing grid operand formats: {sorted(uncovered)}")
    require(results.keys() == records.keys(), "Incomplete functional grids")
    report = {"schema_version": 1, "evidence_sha256": evidence, "scales": SCALES,
              "execution_order": order, "registrations": results,
              "scope": "Native reference comparisons. Scale axes may be input, context, workload or fixed width."}
    (build / "input-grids.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(results)} pins at {len(SCALES)} scales.")


if __name__ == "__main__":
    import argparse

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("--config", default="Debug")
    args = parser.parse_args()
    directory = args.build.resolve()
    (directory / "input-grids.json").unlink(missing_ok=True)
    run_grids(directory, args.config)
