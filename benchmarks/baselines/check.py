"""Compare native migration evidence on the original Linux x86-64 ABI."""
import argparse
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from reporting.contracts import baseline, check_grid, digest, projection, numerical_fingerprint


def verify(report):
    if report["schema"] == "mesh.validated-scale.v1":
        if numerical_fingerprint(report["observations"]) != baseline()["numerical"]:
            raise ValueError("numerical observations or resources changed")
        print(len(report["observations"]), "numerical probes match", baseline()["revision"])
        return
    mode = report["mode"]
    if mode not in ("quick", "full") or report["work_model"] != "mesh.work.v1":
        raise ValueError("expected a complete quick or full report")
    groups = report["specialists"]
    expected = baseline()[mode]
    if groups.keys() != expected.keys():
        raise ValueError("missing or unexpected family")
    for identifier, group in groups.items():
        check_grid(identifier, group, 1 if mode == "quick" else 3)
        if digest(projection(group, native=True)) != expected[identifier]["native"]:
            raise ValueError(f"{identifier} native resources or refusal evidence changed")
    print(mode, len(groups), "families,", sum(len(g["cases"]) for g in groups.values()),
          "cases,", sum(len(g["boundaries"]) for g in groups.values()), "probes match", baseline()["revision"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reports", nargs="+", type=Path)
    for path in parser.parse_args().reports:
        verify(json.loads(path.read_text(encoding="utf-8")))
