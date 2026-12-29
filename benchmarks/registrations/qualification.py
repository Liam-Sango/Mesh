"""Collect independent registration pairs under a bounded, prespecified plan.

All raw reports and environment observations survive rejection. A longer
profile starts a fresh sample, and only unresolved pins are run again.
"""
import argparse
from collections import Counter, defaultdict
from math import sqrt
from pathlib import Path
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from compare import CLOCK_FIELDS, ENVIRONMENT_FIELDS
from inventory.catalogue import read_json, require
from registrations.checkpoint import Journal, identity, locked_directory, remaining
from registrations.compare_pins import check_pairs, read_report, resource_changes
from registrations.control_campaign import BINARY, design, native_check
from registrations.physical import power_table
from registrations.decisions import DEADLINES, decision, overall, read_reviews, transitions
from registrations.inference import controls
from registrations.isolation import read_timed_windows, run_guarded, pair_reasons, select_cpu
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
RECOVERY_DEPTH = 2
REFERENCES_PER_PIN = 3
MIN_REFERENCE_SAMPLES = 12


def fixture_counts(pins):
    inventory = read_json(HERE / "oracle_counts.json")
    require(set(inventory) == set(select()), "oracle inventory differs from registrations")
    return {pin: inventory[pin] + REFERENCES_PER_PIN for pin in pins}


def check_inventory(capture, expected):
    keys = capture["fixtures"]
    require(Counter(k[0] for k in keys) == expected, "missing or extra prepared observations")
    require(all("payload" in row for row in keys.values()), "recapture with typed result fingerprints")
    refs = Counter(k[0] for k in capture["samples"] if k[-1] == "reference")
    require(refs == {pin: REFERENCES_PER_PIN for pin in expected}, "missing reference grid")


class Evidence:
    """Store digests across looks instead of keeping complete captures in RAM."""

    def __init__(self, plan=None):
        self.plan = plan
        self.constants = {}
        self.seen = set()
        self.last_stamp = None

    def fixed(self, key, value):
        token = digest(value)
        require(self.constants.setdefault(key, token) == token, f"unstable evidence for {key}")

    def unique(self, key):
        require(key not in self.seen, "repeated capture time or sample vector")
        self.seen.add(key)

    def check_build(self, side, report):
        """Even the first observation of a binary must match the frozen plan."""
        plan = self.plan
        frozen = plan["identity"]
        provenance = report["provenance"]
        require(provenance["build"] == plan["build"] and
                provenance["revision"] == (plan[side + "_revision"] or None) and
                provenance["library"] == frozen["libraries"][side] and
                provenance["runner_sha256"] == frozen["runner_sha256"],
                f"{side} provenance differs from campaign plan")
        directory = Path(plan[side]).parent
        for source, binary in report["binaries"].items():
            path = directory / ("mesh_pin_" + source)
            require(binary["sha256"] == frozen["builds"][side].get(str(path)),
                    f"{side} binary differs from campaign plan: {source}")

    def accept(self, side, capture, policy, profile, expected, cpu):
        check_inventory(capture, expected)
        report = capture["report"]
        if self.plan is not None:
            self.check_build(side, report)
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
            # Adaptive regrouping must not hide reuse of a pin's raw samples.
            for method in ("pinned", "reference"):
                vector = [(key, capture["samples"][key]["elapsed_ns"], capture["samples"][key]["iterations"])
                          for key in sorted(keys) if key[-1] == method]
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
    command += ["--pins", *pin]
    windows = directory / (side + ".windows")
    env = native_environment(MESH_BENCH_BUILD=args.build, MESH_BENCH_WINDOWS=str(windows.resolve()))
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


def saved_arm(folder, side, state):
    path = folder / (side + "-host.json")
    if not path.exists() and state == "interrupted":
        # A finished output without its monitor record cannot be adjudicated.
        require(not (folder / (side + ".json")).exists(), "orphaned completed capture")
        record = dict(valid=False, reasons=["interrupted"], returncode=None,
                      log=str(folder / (side + ".log")))
        publish(path, record)
        return record
    return read_json(path)


def check_windows(record, capture, path):
    """Every reported batch needs a matching duration in the monitored arm."""
    raw = {}
    read_timed_windows(path, raw)
    require(raw.get("timed_windows") and all(record.get(k) == v for k, v in raw.items()),
            "timing windows changed after capture")
    observed = Counter(end - start for start, end in record["timed_windows"])
    expected = Counter(t for row in capture["samples"].values() for t in row["elapsed_ns"])
    require(observed == expected, "timed windows differ from measured batches")


def record_pair(args, evidence, folder, order, expected, policy, profile, pin, summary):
    state = getattr(args, "attempt_state", "new")
    receipt = dict(directory=folder.name, order=list(order), pins=list(expected), policy=policy,
                   profile=profile, reasons=[], reports={}, accepted=False)
    summary["attempts"].append(receipt)
    adjudicated = False
    try:
        records, pair = {}, {}
        for side in order:
            if state == "new":
                record = capture(args, folder, side, policy, profile, pin)
            else:
                record = saved_arm(folder, side, state)
            records[side] = record
            receipt["reports"][side] = record.get("sha256")
            require("capture_exit" not in record["reasons"], f"benchmark failed, see {record['log']}")
        receipt["reasons"] = pair_reasons(*records.values())
        # Validate every completed arm, even if its partner was interrupted.
        # A timing rejection must never conceal a deterministic mismatch.
        for side, record in records.items():
            path = folder / (side + ".json")
            if record["returncode"] != 0 and not path.exists():
                require(receipt["reports"][side] is None, "missing interrupted capture")
                continue
            require(fingerprint(path) == receipt["reports"][side], "report changed after capture")
            pair[side] = read_report(path)
            evidence.accept(side, pair[side], policy, profile, expected, args.cpu)
            if record["valid"]:
                check_windows(record, pair[side], folder / (side + ".windows"))
        if len(pair) < 2:
            require(receipt["reasons"], "capture failed without an explanation")
            adjudicated = True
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
        if len(refs) >= MIN_REFERENCE_SAMPLES:
            center = receipt["reference_ratio"] = reference_center(refs)
            if center < 0.8 or center > 1.25:
                receipt["reasons"].append("reference_drift")
        receipt["accepted"] = not receipt["reasons"]
        adjudicated = True
        return ratios if receipt["accepted"] else None
    except (OSError, ValueError, KeyError, TypeError, ArithmeticError) as error:
        receipt["reasons"].append("invalid_evidence")
        receipt["error"] = str(error)
        summary["status"] = "invalid_evidence"
        adjudicated = True
        publish(args.output / "report.json", summary)
        raise
    finally:
        # Ctrl+C may leave one or both arms pending. A partial verdict would
        # conflict with the interruption receipts reconstructed on resume.
        if adjudicated:
            path = folder / "pair.json"
            if state == "sealed" or path.exists():
                require(read_json(path) == receipt, "replayed pair differs from stored verdict")
            else:
                publish(path, receipt)


def collect(args, evidence, policy, stage, profile, target, pin, expected, summary):
    ratios = defaultdict(list)

    def visit(pins, inventory, inherited, depth):
        group = digest(list(inventory))[:16]
        accepted, rejected = inherited, 0
        while accepted < target and rejected <= args.retries and remaining(args):
            attempt = accepted - inherited + rejected
            folder = args.output / f"{policy}-{stage}-{group}-{attempt:03d}"
            if hasattr(args, "journal"):
                args.attempt_state = args.journal.begin(folder)
            else:
                folder.mkdir()
            # Each pin retains its accepted prefix even as its group changes.
            order = SIDES if accepted % 2 == 0 else SIDES[::-1]
            values = record_pair(args, evidence, folder, order, inventory, policy, profile, pins, summary)
            if hasattr(args, "journal"):
                args.journal.finish(folder)
            if values is None:
                rejected += 1
                continue
            for key, value in values.items():
                ratios[key].append(value)
            accepted += 1

        segment = dict(group=group, pins=list(inventory), inherited=inherited, collected=accepted - inherited,
                       accepted=accepted, rejected=rejected)
        # A split must retain enough reference cases for the existing drift
        # alarm whenever the parent has enough scheduled reference cases.
        half = len(inventory) // 2
        reference_grid = len(inventory) * REFERENCES_PER_PIN >= MIN_REFERENCE_SAMPLES
        can_split = half and (not reference_grid or half * REFERENCES_PER_PIN >= MIN_REFERENCE_SAMPLES)
        if accepted == target:
            segment["status"] = "complete"
        elif rejected <= args.retries:
            segment["status"] = "slice_budget"
        elif args.retries and depth < RECOVERY_DEPTH and can_split:
            # Rejection exhaustion alone drives the split. Never inspect any
            # Mesh ratio to choose a subgroup or to extend a sample.
            segment["status"] = "split"
            segment["subgroups"] = [visit(subgroup, {name: inventory[name] for name in subgroup},
                                         accepted, depth + 1)
                                    for subgroup in groups(inventory, (len(inventory) + 1) // 2)]
            segment["accepted"] = min(child["accepted"] for child in segment["subgroups"])
        else:
            segment["status"] = "retries_exhausted"
        return segment

    segment = visit(pin, expected, 0, 0)
    if segment["status"] != "complete":
        summary.setdefault("recovery", []).append(dict(policy=policy, stage=stage, profile=profile,
                                                        target=target, **segment))
    return ratios, segment["accepted"]


def groups(pending, size):
    """Partition sorted implementation IDs into balanced groups."""
    pins = sorted(pending)
    count = (len(pins) + size - 1) // size
    for i in range(count):
        yield pins[i * len(pins) // count:(i + 1) * len(pins) // count]


def assess_policy(args, policy, evidence, summary):
    pending = set(args.counts)
    results = {}
    for stage, (profile, target) in enumerate(PLANS[args.plan]):
        if not pending or not remaining(args):
            break
        # Group by implementation. A probe executable can also run supporting
        # cases, but a resolved fixture can never be replaced by a later look.
        for pin in groups(pending, getattr(args, "group_size", 32)):
            if not remaining(args):
                break
            expected = {name: args.counts[name] for name in pin}
            ratios, accepted = collect(args, evidence, policy, stage, profile, target, pin, expected, summary)
            # Recovery may complete some pins ahead of others. Inference uses
            # each fixture's own sample; the look count is the group minimum.
            summary["looks"].append(dict(policy=policy, pins=pin, profile=profile, target=target,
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
        # A group with no accepted pairs has no rows yet. Its entire
        # inventory remains unresolved and must advance to the next look.
        resolved = Counter(row["pin"] for row in results.values() if row["status"] != "inconclusive")
        pending = {pin for pin, count in args.counts.items() if resolved[pin] < count}
    counts = Counter(row["status"] for row in results.values())
    missing = sum(args.counts.values()) - len(results)
    counts["inconclusive"] += missing
    return dict(counts=dict(counts), missing=missing, fixtures=list(results.values()))


def qualify(args):
    args.resume = getattr(args, "resume", False)
    args.controls_only = getattr(args, "controls_only", False)
    args.group_size = getattr(args, "group_size", 32)
    with locked_directory(args.output, args.resume):
        return campaign(args)


def campaign(args):
    for side in SIDES:
        path = getattr(args, side).resolve()
        require(path.is_file(), f"missing {side} benchmark binary")
        setattr(args, side, path)
    require(args.candidate.with_name(BINARY).is_file(), "build the native controls first")
    # The runner resolves the pin executables relative to the supplied path.
    same = args.baseline.parent.samefile(args.candidate.parent)
    require(not same or args.baseline_revision == args.candidate_revision,
            "one pin directory cannot represent two source revisions")
    require(not same or args.controls_only or args.plan == "diagnostic", "use distinct pin directories for qualification")
    pins = select(operation=args.operation)
    if args.operation:
        require(list(pins) == [args.operation], "specify an exact implementation ID")
    args.counts = fixture_counts(pins)
    args.family = sum(args.counts.values()) * len(args.models)
    args.approvals = read_reviews(args.reviews)
    plan_path = args.output / "plan.json"
    selection = {}
    if args.resume:
        stored = read_json(plan_path)
        require(args.cpu in (None, stored["cpu"]), "cannot change CPU on resume")
        args.cpu = stored["cpu"]
        selection = stored["selection"]
    args.cpu = select_cpu(args.cpu, profile=selection if args.cpu is None else None)
    plan = dict(same_pin_directory=same, models=args.models, plan=args.plan, looks=PLANS[args.plan], family_size=args.family,
                threshold=1.15, family_alpha=0.05, cpu=args.cpu, cpu_ceiling=args.cpu_ceiling,
                retries=args.retries, group_size=args.group_size, timeout=args.timeout, build=args.build,
                identity=identity(args), selection=selection, physical=design(args.plan),
                controls_only=args.controls_only, recovery_depth=RECOVERY_DEPTH if args.retries else 0,
                baseline=str(args.baseline), candidate=str(args.candidate), operation=args.operation,
                baseline_revision=args.baseline_revision, candidate_revision=args.candidate_revision,
                reviews=args.approvals, expected=args.counts)
    if args.resume:
        require(digest(plan) == digest(stored), "resume requires the original plan, host and builds")
    else:
        publish(plan_path, plan)
    args.journal = Journal(args.output, plan, args.resume)
    args.control_sha256 = plan["identity"]["builds"]["candidate"][str(
        args.candidate.with_name(BINARY))]
    try:
        return execute(args, plan)
    except (OSError, ValueError, KeyError, TypeError, ArithmeticError) as error:
        args.journal.fail()
        path = args.output / "report.json"
        if path.is_file():
            invalid = read_json(path)
            invalid.update(status="invalid_evidence", error=str(error))
            publish(path, invalid)
        raise


def execute(args, plan):
    summary = dict(schema="mesh.qualification.v3", slice_seconds=args.seconds, plan=plan, attempts=[], looks=[], policies={},
                   deterministic_changes={}, deadline_changes=[], status="incomplete")
    destination = args.output / "report.json"
    publish(destination, summary)
    args.end = None
    # Publish statistical checks even when the physical gate blocks collection.
    summary["controls"] = controls()
    summary["control_power"] = power_table()
    publish(destination, summary)
    summary["native_controls"] = native_check(args)
    physical = summary["native_controls"]
    eligible = summary["controls"]["passed"] and summary["control_power"]["target_met"] and physical["passed"]
    pending = physical.get("counts", {}).get("pending", 0)
    summary["measurement_gate"] = dict(synthetic=summary["controls"]["passed"],
                                       power=summary["control_power"]["target_met"],
                                       physical=physical["passed"], pending=pending)
    print("Control outcomes", physical.get("counts"), destination, flush=True)
    if pending or args.controls_only or (not eligible and args.plan != "diagnostic"):
        require(not args.journal.replaying(), "unused control checkpoint entries")
        summary["status"] = "incomplete" if pending else "controls_passed" if eligible else "invalid_controls"
        summary["unmeasured"] = args.family
        publish(destination, summary)
        return 0 if summary["status"] == "controls_passed" else 2
    publish(destination, summary)
    evidence = Evidence(plan)
    totals = Counter()
    for policy in args.models:
        result = assess_policy(args, policy, evidence, summary)
        require(sum(result["counts"].values()) == sum(args.counts.values()),
                f"incomplete decision inventory for {policy}")
        summary["policies"][policy] = result
        totals.update(result["counts"])
        print(policy, result["counts"], "missing", result["missing"], flush=True)
        publish(destination, summary)
    require(not args.journal.replaying(), "unused attempt in checkpoint")
    summary["status"] = overall(totals, summary["deterministic_changes"])
    if summary["status"] == "passed" and not eligible:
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
    parser.add_argument("--controls-only", action="store_true",
                        help="evaluate statistical and physical controls without collecting registrations")
    parser.add_argument("--operation", help="exact implementation ID for a focused review")
    parser.add_argument("--reviews", type=Path)
    parser.add_argument("--group-size", type=int, default=32, help="maximum registrations per pair")
    parser.add_argument("--resume", action="store_true", help="revalidate a checkpoint and continue its schedule")
    parser.add_argument("--cpu", type=int)
    parser.add_argument("--cpu-ceiling", type=float, default=70)
    parser.add_argument("--retries", type=int, default=3, help="additional attempts per look")
    parser.add_argument("--timeout", type=int, default=1800, help="seconds per arm")
    parser.add_argument("--seconds", type=int, default=86400, help="stop scheduling new pairs after this budget")
    args = parser.parse_args()
    try:
        require(1 <= args.group_size <= 394, "group size outside 1..394")
        require(len(set(args.models)) == len(args.models), "duplicate accounting policy")
        require(0 < args.cpu_ceiling <= 70 and args.retries >= 0 and min(args.timeout, args.seconds) > 0,
                "invalid resource limits")
        return qualify(args)
    except (OSError, ValueError, KeyError, TypeError, ArithmeticError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    sys.exit(main())
