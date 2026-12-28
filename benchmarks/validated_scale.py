"""Validate the separate continuous-calculation capacity sweep with exact fractions."""
from fractions import Fraction
import json
from pathlib import Path
import platform
import struct
import subprocess

MAXIMA = {84: 256, 87: 32, 96: 64, 97: 16, 98: 64}
COLUMNS = ("size", "variant", "budget", "admitted", "status", "repeat_status",
           "setup_us", "first_us", "repeat_us", "work", "peak_bytes", "fixture_bytes",
           "output_payload_bytes", "coefficient_bits")
STATUSES = {0: "ok", 4: "budget", 5: "range", 6: "inconclusive"}


def expected(ident, n, variant):
    if ident == 84:
        if not variant:
            return (n, n)
        radius = n + Fraction(1, 2 ** (n - 1))
        return (-radius, radius)
    if ident == 87:
        return (Fraction(1, n),)
    if ident == 96:
        return (variant + 1,) * 2
    if ident == 97:
        radius = 1 - Fraction(1, variant + 1)
        return (1 - radius, 1 + radius)
    # x' = 1 or x' = x. Apply the exact cubic and the certified gain.
    h = Fraction(1, 16)
    center, radius = 1, 0
    for _ in range(n):
        if center + radius + h * (4 if variant else 1) > 4:
            return None
        if variant:
            center *= 1 + h + h**2 / 2 + h**3 / 6
            radius = radius / (1 - h) + 4 * h**4 / 24
        else:
            center += h
    return (center - radius, center + radius)


def validate(output):
    rows = []
    for line in output.splitlines():
        name, *items = line.split()
        row = dict(zip(COLUMNS, map(int, items[:len(COLUMNS)]), strict=True))
        row["specialist"] = name
        ident = int(name[1:])
        answer = expected(ident, row["size"], row["variant"])
        statuses = row["status"], row["repeat_status"]
        if (row["admitted"] not in (0, 1) or row["work"] > row["budget"]
                or row["peak_bytes"] > 256 * 1024 * 1024
                or any(code not in STATUSES for code in statuses)
                or (not row["admitted"] and statuses[0] == 0)
                or (statuses[0] and statuses[1] != statuses[0])
                or (statuses[0] == 0 and statuses[1] not in (0, 4))
                or (statuses[0] == 6 and answer is not None)):
            raise ValueError(f"invalid scale outcome {line}")
        values = tuple(Fraction(x) for x in items[len(COLUMNS):])
        if (answer is None and 0 in statuses) or values != (answer or ()) * statuses.count(0):
            raise ValueError(f"wrong scale observation {line}")
        row["status"], row["repeat_status"] = (STATUSES[s] for s in statuses)
        if row["first_us"] == -1:
            row["first_us"] = None
        if row["repeat_us"] == -1:
            row["repeat_us"] = None
            row["repeat_status"] = "not_run"
        row["values"] = items[len(COLUMNS):]
        rows.append(row)
    large = min(2**44, 2 ** (8 * struct.calcsize("P")) - 1)
    grid = [(f"S{ident}", 2**i, v, budget) for ident, limit in MAXIMA.items()
            for v in (0, 1) for i in range(limit.bit_length()) for budget in (100000000, large)]
    if [(r["specialist"], r["size"], r["variant"], r["budget"]) for r in rows] != grid:
        raise ValueError("incomplete validated scale sweep")
    for ident in MAXIMA:
        for variant in (0, 1):
            group = [r for r in rows if r["specialist"] == f"S{ident}" and r["variant"] == variant]
            if not any(r["repeat_status"] == "ok" for r in group):
                raise ValueError(f"no reusable plan for S{ident} variant {variant}")
    return rows


def run_scale(binary, destination):
    run = subprocess.run([str(binary.resolve()), "--validated-scale"], stdout=subprocess.PIPE,
                         text=True, check=True)
    rows = validate(run.stdout)
    path = Path(destination or binary.parent / "validated-scale.json")
    path.parent.mkdir(parents=True, exist_ok=True)
    counts = dict(attempted=len(rows), admitted=sum(r["admitted"] for r in rows),
                  answered=sum(r["status"] == "ok" for r in rows),
                  repeated=sum(r["repeat_status"] == "ok" for r in rows))
    report = dict(schema="mesh.validated-scale.v1", platform=platform.platform(),
                  timing="process_cpu_us", work_model="mesh.work.v1", counts=counts, observations=rows)
    path.write_text(json.dumps(report, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    print(" ".join(f"{key}={value}" for key, value in counts.items()))
    print(f"Saved {path}")
