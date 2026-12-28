"""Checked comparison designs, independent of the timing report being validated."""
from pathlib import Path

from inventory.catalogue import read_json, require

DESIGNS = Path(__file__).with_name("comparisons.json")
KINDS = {"input", "context", "workload", "fixed_width"}


def catalogue(registry, owners):
    designs = read_json(DESIGNS)
    require(designs.keys() == registry.keys(), "comparison inventory differs from the registry")
    for pin, design in designs.items():
        sizes = design["sizes"]
        require(design["kind"] in KINDS and design["grid"] == owners[registry[pin]["specialist"]]
                and all(isinstance(design[field], str) and design[field].strip()
                        for field in ("axis", "method", "scope")) and
                len(sizes) == 3 and all(type(n) is int for n in sizes) and 0 < sizes[0] < sizes[1] < sizes[2],
                f"{pin}: invalid comparison design")
    return designs


def check_reference(pin, design, reference, scales):
    expected = design["sizes"][scales.index(reference["scale"])]
    require(type(reference["size"]) is int and reference["size"] == expected
            and all(reference[key] == design[key] for key in ("method", "axis", "scope")),
            f"{pin}: comparison differs from the checked design")
