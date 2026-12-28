"""Collect independent registration pairs under a bounded, prespecified plan.

All raw reports and environment observations survive rejection. A longer
profile starts a fresh sample, and only unresolved pins are run again.
"""
import argparse
from collections import Counter, defaultdict
from math import sqrt
from pathlib import Path
import sys
import time

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from compare import CLOCK_FIELDS, ENVIRONMENT_FIELDS
from inventory.catalogue import read_json, require
from registrations.compare_pins import check_pairs, read_report, resource_changes
from registrations.controls import validate as validate_controls
from registrations.decisions import DEADLINES, decision, overall, read_reviews, transitions
from registrations.inference import controls
from registrations.isolation import run_guarded, pair_reasons, select_cpu
from registrations.report import select
from reporting.contracts import digest
from reporting.evidence import fingerprint, native_environment, publish

HERE = Path(__file__).resolve().parent
# Independent looks. The quick diagnostic exercises the entire capture and
# resource path but cannot earn a performance pass with a single pair.
PLANS = {
    "diagnostic": (("quick", 1),),
    "standard": (("standard", 24), ("precise", 32)),
    "release": (("standard", 24), ("precise", 32), ("release", 48)),
}
MODELS = ("v1", "guaranteed", "incremental")
SIDES = ("baseline", "candidate")


def fixture_counts(pins):
    inventory = read_json(HERE / "oracle_counts.json")
    require(set(inventory) == set(select()), "oracle inventory differs from registrations")
    return {pin: inventory[pin] + 3 for pin in pins}


def check_inventory(capture, expected):
    keys = capture["fixtures"]
    require(Counter(k[0] for k in keys) == expected, "missing or extra prepared observations")
    require(all("payload" in row for row in keys.values()), "recapture with typed result fingerprints")
    refs = Counter(k[0] for k in capture["samples"] if k[-1] == "reference")
    require(refs == {pin: 3 for pin in expected}, "missing reference grid")


class Evidence:
    """Store digests across looks instead of keeping complete captures in RAM."""

    def __init__(self):
        self.constants = {}
        self.seen = set()
        self.last_stamp = None

    def fixed(self, key, value):
        token = digest(value)
        require(self.constants.setdefault(key, token) == token, f"unstable evidence for {key}")

    def unique(self, key):
        require(key not in self.seen, "repeated capture time or sample vector")
        self.seen.add(key)

    def accept(self, side, capture, policy, profile, expected, cpu):
        check_inventory(capture, expected)
        report = capture["report"]
        require(report.get("work_policy", "v1") == policy and report["timing_profile"] == profile,
                "unexpected work policy or timing profile")
        stamp = capture["stamp"]
        require(self.last_stamp is None or self.last_stamp < stamp, "nonchronological capture")
        self.last_stamp = stamp
        provenance = report["provenance"]
        require(provenance["affinity"] == [cpu], "capture ran outside the selected CPU")
        self.fixed("environment", [report["budget"], report["platform"], *(
            provenance[k] for k in (*ENVIRONMENT_FIELDS, "python", "runner_sha256",
                                     "runner_revision", "runner_dirty"))])
        self.fixed(("build", side), [provenance[k] for k in ("library", "revision", "dirty")])
        for name, binary in report["binaries"].items():
            self.fixed((side, name), binary["sha256"])
            self.fixed(("clock", profile, name),
                       [binary["clock"][k] for k in (*CLOCK_FIELDS, "target_batch_ns")])
        identities = defaultdict(list)
        for key in capture["samples"]:
            identities[key[0]].append(key)
        model = report["work_model"]
        for pin, keys in identities.items():
            self.fixed(("inventory", model, pin), sorted(keys))
        for method in ("pinned", "reference"):
            vector = [(key, sample["elapsed_ns"], sample["iterations"])
                      for key, sample in sorted(capture["samples"].items()) if key[-1] == method]
            self.unique((method, digest(vector)))
        for key, row in capture["fixtures"].items():
            self.fixed((model, key), row)
            resources = {k: v for k, v in capture["resources"][key].items() if k not in DEADLINES}
            self.fixed((side, policy, key), resources)


def capture(args, directory, side, policy, profile, pin):
    output = directory / (side + ".json")
    command = [sys.executable, str(HERE.parent / "run.py"), "--registrations",
               "--binary", str(getattr(args, side)), "--timing-profile", profile, "--json", str(output)]
    if policy != "v1":
        command += ["--work-policy", policy]
    if pin:
        command += ["--operation", pin]
    env = native_environment(MESH_BENCH_BUILD=args.build)
    revision = getattr(args, side + "_revision")
    if revision:
        env["MESH_BENCH_REVISION"] = revision
    record = run_guarded(command, env, args.cpu, directory / (side + ".log"),
                         cpu_ceiling=args.cpu_ceiling, timeout=args.timeout)
    if output.is_file():
        record["sha256"] = fingerprint(output)
    publish(directory / (side + "-host.json"), record)
    return record


def ratio(old, new):
    if old["near_clock_floor"] or new["near_clock_floor"] or min(old["median_ns"], new["median_ns"]) <= 0:
        return None
    return new["median_ns"] / old["median_ns"]


def reference_center(values):
    """The midpoint in log space is reciprocal when build order reverses."""
    ordered = sorted(values)
    mid = len(ordered) // 2
    return ordered[mid] if len(ordered) % 2 else sqrt(ordered[mid - 1] * ordered[mid])


def record_pair(args, evidence, folder, order, expected, policy, profile, pin, summary):
    receipt = dict(directory=folder.name, order=order, reasons=[], reports={}, accepted=False)
    summary["attempts"].append(receipt)
    try:
        records, pair = {}, {}
        for side in order:
            record = records[side] = capture(args, folder, side, policy, profile, pin)
            receipt["reports"][side] = record.get("sha256")
            require("capture_exit" not in record["reasons"], f"benchmark failed, see {record['log']}")
        receipt["reasons"] = pair_reasons(*records.values())
        # Validate every completed arm, even if its partner was interrupted.
        # A timing rejection must never conceal a deterministic mismatch.
        for side, record in records.items():
            if record["returncode"] != 0:
                continue
            path = folder / (side + ".json")
            require(fingerprint(path) == receipt["reports"][side], "report changed after capture")
            pair[side] = read_report(path)
            evidence.accept(side, pair[side], policy, profile, expected, args.cpu)
        if len(pair) < 2:
            require(receipt["reasons"], "capture failed without an explanation")
            return None
        baseline, candidate = pair["baseline"], pair["candidate"]
        check_pairs([baseline], [candidate], minimum=1)
        require((baseline["stamp"] < candidate["stamp"]) == (order[0] == "baseline"),
                "capture timestamps disagree with scheduled order")
        changes = resource_changes([(baseline, candidate)])
        for change in changes:
            change["pair"] = folder.name
        exact, deadlines = transitions(policy, changes, args.approvals)
        for key, event in exact.items():
            summary["deterministic_changes"].setdefault(key, dict(event, pairs=[]))["pairs"].extend(event["pairs"])
        summary["deadline_changes"].extend(deadlines)
        ratios = {key: ratio(sample, candidate["samples"][key]) for key, sample in baseline["samples"].items()}
        # Independent reference times serve as a common-mode alarm only.
        # Never divide the measured Mesh times by reference performance.
        refs = [v for k, v in ratios.items() if k[-1] == "reference" and v is not None]
        if len(refs) >= 12:
            center = receipt["reference_ratio"] = reference_center(refs)
            if center < 0.8 or center > 1.25:
                receipt["reasons"].append("reference_drift")
        receipt["accepted"] = not receipt["reasons"]
        return ratios if receipt["accepted"] else None
    except (OSError, ValueError, KeyError, TypeError, ArithmeticError) as error:
        receipt["reasons"].append("invalid_evidence")
        receipt["error"] = str(error)
        summary["status"] = "invalid_evidence"
        publish(args.output / "report.json", summary)
        raise
    finally:
        publish(folder / "pair.json", receipt)


def collect(args, evidence, policy, stage, profile, target, pin, expected, summary):
    ratios = defaultdict(list)
    accepted = 0
    # Repeat a rejected order to keep the accepted sequence balanced.
    for attempt in range(target + args.retries):
        if accepted == target or time.monotonic() >= args.end:
            break
        folder = args.output / f"{policy}-{stage}-{pin or 'all'}-{attempt:03d}"
        folder.mkdir()
        order = SIDES if accepted % 2 == 0 else SIDES[::-1]
        values = record_pair(args, evidence, folder, order, expected, policy, profile, pin, summary)
        if values is not None:
            for key, value in values.items():
                ratios[key].append(value)
            accepted += 1
    return ratios, accepted


def assess_policy(args, policy, evidence, summary):
    pending = set(args.counts)
    results = {}
    for stage, (profile, target) in enumerate(PLANS[args.plan]):
        if not pending or time.monotonic() >= args.end:
            break
        # Group by implementation. A probe executable can also run supporting
        # cases, but a resolved fixture can never be replaced by a later look.
        queue = sorted(pending) if stage else [args.operation]
        for pin in queue:
            if time.monotonic() >= args.end:
                break
            expected = {pin: args.counts[pin]} if pin else args.counts
            ratios, accepted = collect(args, evidence, policy, stage, profile, target, pin, expected, summary)
            summary["looks"].append(dict(policy=policy, operation=pin, profile=profile, target=target,
                                         accepted=accepted, fixtures=sum(expected.values())))
            for key, values in ratios.items():
                if key[-1] != "pinned":
                    continue
                row = results.setdefault(key, dict(pin=key[0], source=key[1], shape=key[2], history=[]))
                if row.get("status", "inconclusive") != "inconclusive":
                    continue
                outcome = decision(values, args.family, len(PLANS[args.plan]), target)
                row["history"].append(dict(profile=profile, ratios=values, inference=outcome,
                                           reference_ratios=ratios.get((*key[:3], "reference"))))
                row["status"] = outcome["status"]
        pending = {row["pin"] for row in results.values() if row["status"] == "inconclusive"}
        if not results:
            break
    counts = Counter(row["status"] for row in results.values())
    missing = sum(args.counts.values()) - len(results)
    counts["inconclusive"] += missing
    return dict(counts=dict(counts), missing=missing, fixtures=list(results.values()))


def native_attempt(args, folder):
    """Run the same executable in both arms, with a known step-count ratio."""
    binary = args.candidate.with_name("mesh_benchmark_controls")
    output = folder / "native.json"
    command = [sys.executable, str(HERE / "controls.py"), "--binary", str(binary), "--json", str(output)]
    record = run_guarded(command, native_environment(MESH_BENCH_BUILD=args.build), args.cpu,
                         folder / "native.log", cpu_ceiling=args.cpu_ceiling, timeout=args.timeout)
    publish(folder / "native-host.json", record)
    if not output.is_file():
        return dict(passed=False, reasons=record["reasons"],
                    retryable=not record["valid"] and "capture_exit" not in record["reasons"])
    result = dict(passed=False, reasons=list(record["reasons"]))
    try:
        result["sha256"] = fingerprint(output)
        report = read_json(output)
        validate_controls(report, binary, 64)
        provenance = report["provenance"]
        require(provenance["affinity"] == [args.cpu] and provenance["build"] == args.build,
                "native control environment mismatch")
        result["passed"] = record["valid"] and report["matches_expectations"]
        if not report["matches_expectations"]:
            result["reasons"].append("unexpected_control_verdict")
    except (OSError, ValueError, KeyError, TypeError, ArithmeticError) as error:
        result["reasons"].append("invalid_evidence")
        result["error"] = str(error)
    return result


def native_check(args):
    """Retry interruptions only. Never resample a completed control verdict."""
    attempts = []
    for index in range(args.retries + 1):
        if time.monotonic() >= args.end:
            break
        folder = args.output / f"controls-{index:03d}"
        folder.mkdir()
        record = native_attempt(args, folder)
        attempts.append(dict(directory=folder.name, **record))
        if not record.get("retryable"):
            break
    return dict(passed=bool(attempts and attempts[-1]["passed"]), attempts=attempts)


def qualify(args):
    for side in SIDES:
        path = getattr(args, side).resolve()
        require(path.is_file(), f"missing {side} benchmark binary")
        setattr(args, side, path)
    require(args.candidate.with_name("mesh_benchmark_controls").is_file(), "build the native controls first")
    # The runner resolves the pin executables relative to the supplied path.
    same = args.baseline.parent.samefile(args.candidate.parent)
    require(not same or args.baseline_revision == args.candidate_revision,
            "one pin directory cannot represent two source revisions")
    require(not same or args.plan == "diagnostic", "use distinct pin directories for qualification")
    pins = select(operation=args.operation)
    if args.operation:
        require(list(pins) == [args.operation], "specify an exact implementation ID")
    args.counts = fixture_counts(pins)
    args.family = sum(args.counts.values()) * len(args.models)
    args.approvals = read_reviews(args.reviews)
    args.cpu = select_cpu(args.cpu)
    args.output.mkdir(parents=True, exist_ok=False)
    plan = dict(same_pin_directory=same, models=args.models, plan=args.plan, looks=PLANS[args.plan], family_size=args.family,
                threshold=1.15, family_alpha=0.05, cpu=args.cpu, cpu_ceiling=args.cpu_ceiling,
                retries=args.retries, seconds=args.seconds, timeout=args.timeout, build=args.build,
                baseline=str(args.baseline), candidate=str(args.candidate), operation=args.operation,
                baseline_revision=args.baseline_revision, candidate_revision=args.candidate_revision,
                reviews=args.approvals, expected=args.counts)
    publish(args.output / "plan.json", plan)
    summary = dict(schema="mesh.qualification.v1", plan=plan, attempts=[], looks=[], policies={},
                   deterministic_changes={}, deadline_changes=[], status="incomplete")
    destination = args.output / "report.json"
    publish(destination, summary)
    args.end = time.monotonic() + args.seconds
    summary["native_controls"] = native_check(args)
    publish(destination, summary)
    if not summary["native_controls"]["passed"] and args.plan != "diagnostic":
        summary["status"] = "invalid_controls"
        publish(destination, summary)
        print("Native controls did not qualify this host.", destination)
        return 2
    evidence = Evidence()
    totals = Counter()
    for policy in args.models:
        result = assess_policy(args, policy, evidence, summary)
        require(sum(result["counts"].values()) == sum(args.counts.values()),
                f"incomplete decision inventory for {policy}")
        summary["policies"][policy] = result
        totals.update(result["counts"])
        print(policy, result["counts"], "missing", result["missing"], flush=True)
        publish(destination, summary)
    summary["controls"] = controls()
    summary["status"] = overall(totals, summary["deterministic_changes"])
    if summary["status"] == "passed" and not (
            summary["controls"]["passed"] and summary["native_controls"]["passed"]):
        summary["status"] = "invalid_controls"
    publish(destination, summary)
    print("Assessment", summary["status"], destination)
    return {"passed": 0, "regression": 1}.get(summary["status"], 2)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for side in SIDES:
        parser.add_argument("--" + side + "-revision", help="optional source revision of this build")
        parser.add_argument("--" + side, type=Path, required=True, help="path to mesh_benchmark")
    parser.add_argument("--build", required=True, help="common compiler and optimization flags")
    parser.add_argument("--output", required=True, type=Path, help="new evidence directory")
    parser.add_argument("--plan", choices=PLANS, default="standard")
    parser.add_argument("--models", nargs="+", choices=MODELS, default=list(MODELS))
    parser.add_argument("--operation", help="exact implementation ID for a focused review")
    parser.add_argument("--reviews", type=Path)
    parser.add_argument("--cpu", type=int)
    parser.add_argument("--cpu-ceiling", type=float, default=70)
    parser.add_argument("--retries", type=int, default=3, help="additional attempts per look")
    parser.add_argument("--timeout", type=int, default=1800, help="seconds per arm")
    parser.add_argument("--seconds", type=int, default=86400, help="stop scheduling new pairs after this budget")
    args = parser.parse_args()
    try:
        require(len(set(args.models)) == len(args.models), "duplicate accounting policy")
        require(0 < args.cpu_ceiling <= 70 and args.retries >= 0 and min(args.timeout, args.seconds) > 0,
                "invalid resource limits")
        return qualify(args)
    except (OSError, ValueError, KeyError, TypeError, ArithmeticError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    sys.exit(main())
