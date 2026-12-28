"""Migration fingerprints for the original quick and full fixture grids."""
import hashlib
import json
from functools import lru_cache
from pathlib import Path


@lru_cache(maxsize=1)
def baseline():
    path = Path(__file__).resolve().parents[1] / "baselines/2e81978.json"
    return json.loads(path.read_text(encoding="utf-8"))


def digest(records):
    data = json.dumps(records, sort_keys=True, separators=(",", ":"), allow_nan=False)
    return hashlib.sha256(data.encode()).hexdigest()


def projection(group, native=False):
    """Include field membership even for machine-dependent observations."""
    records = {}
    for section in ("cases", "boundaries"):
        rows = []
        for row in group[section]:
            record = {}
            for key, value in row.items():
                if key == "context_usage":
                    continue
                if key.endswith("_us"):
                    record[key] = "timer"
                elif not native and (key == "byte_cap" or "bytes" in key or "peak" in key or "work" in key
                                     or key.endswith(("_stage", "_emitted", "_materialized"))
                                     or section == "boundaries" and value in ("budget", "infeasible", "ok")):
                    record[key] = None
                else:
                    record[key] = value
            rows.append(record)
        records[section] = rows
    return dict(name=group["name"], routes=group["routes"], **records)


def check_grid(identifier, group, seeds):
    entry = baseline()["quick" if seeds == 1 else "full"][identifier]
    if digest(projection(group)) != entry["fixtures"]:
        raise ValueError(f"{identifier} fixture, answer, route or measurement contract changed")
    for row in group["cases"] + group["boundaries"]:
        for key, value in row.items():
            if key == "construction_us":
                if type(value) not in (float, int) or not 0 <= value < float("inf"):
                    raise ValueError("invalid construction time")
            elif key.endswith("_us") and not isinstance(value, dict):
                raise ValueError(f"{identifier} missing timing series for {key}")
            if ("bytes" in key or "peak" in key or "work" in key) and (
                    type(value) is not int or value < 0):
                raise ValueError(f"{identifier} invalid resource field {key}")


def numerical_fingerprint(rows):
    return digest([{k: v for k, v in row.items() if not k.endswith("_us")} for row in rows])
