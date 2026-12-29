"""Run the development benchmark and validate a complete, fresh report."""
import argparse
import tempfile
import platform
import subprocess
import sys
from pathlib import Path

if sys.version_info < (3, 10):
    raise SystemExit("Mesh development tools require Python 3.10 or later.")

from reporting.grid import REDUCTION_JOBS, catalogue_entries, parse, samples
from reporting.evidence import REGISTRATION_TIMING_PROFILES, measurements, native_environment, provenance, publish


def summary(results, selection=None):
    print("Checked cases    routed us     ref 1 us     ref 2 us   peak B  timing         specialist")
    for identifier, group in results.items():
        rows = [r for index, r in enumerate(group["cases"])
                if not selection or index in selection["rows"][identifier]]
        def span(method):
            totals = [sum(samples(r, r["references"][method] if isinstance(method, int) else method))
                      for r in rows]
            return f"{min(totals):.3g}-{max(totals):.3g}"
        peak = max(r.get("routed_peak_bytes", r.get("routed_peak")) for r in rows)
        print(f"{identifier} {len(rows):6} {span('routed'):>13} {span(0):>12} "
              f"{span(1):>12} {peak:8}  {rows[0]['timing']:14} {group['name']}")
    print("Ranges across cases use medians, summed for phased runs. Peak is Mesh routed live bytes.")
    print("Reference names, memory bounds, scales, direct calls and boundary checks are in JSON.")


def selected_families(args, families):
    from inventory.catalogue import resolve_operation

    if args.specialist and args.specialist not in families:
        raise ValueError("unknown specialist " + args.specialist)
    selected = {i: f for i, f in families.items() if not args.specialist or args.specialist == i}
    if not args.operation:
        return selected, []
    matches = resolve_operation(args.operation, args.specialist)
    pins = {r["implementation"] for r in matches}
    for identifier, family in list(selected.items()):
        workloads = [w for w in family["workloads"] if pins.intersection(w["pipeline"])]
        if not workloads:
            del selected[identifier]
    if not selected:
        raise ValueError("no timed pipeline for operation " + args.operation)
    return selected, sorted(pins)


def selection_rows(results, selected, pins):
    from inventory.catalogue import workload_for
    return {i: [index for index, row in enumerate(g["cases"])
                if set(pins).intersection(workload_for(selected[i], row)["pipeline"])]
            for i, g in results.items()}


def measure(args, mode, selected, pins, sweeps, directory):
    from inventory.catalogue import verify_report, workload_for
    from reporting.scaling import reach, transitions

    fixed = (args.work_cap or 1000000, args.byte_cap or 1048576) if mode == "capacity" else None
    precise = args.precise or mode == "scaling"
    seeds = 1 if mode == "quick" else 3
    command = [str(args.binary.resolve())]
    if fixed:
        command.extend(["--capacity", *map(str, fixed)])
    else:
        command.append("--quick" if seeds == 1 else "--full")
    if len(selected) == 1:
        command.append(next(iter(selected)))
    raw = directory / "samples.jsonl"
    env = native_environment(MESH_BENCH_SAMPLES=str(raw), MESH_BENCH_PRECISE=str(int(precise)))
    run = subprocess.run(command, stdout=subprocess.PIPE, text=True, check=True, env=env)
    expected = {s["id"]: s["slug"] for s in catalogue_entries() if len(selected) != 1 or s["id"] in selected}
    results = parse(run.stdout, expected, seeds, fixed)
    data = measurements(raw, results, precise)
    results = {i: group for i, group in results.items() if i in selected}
    data["metrics"] = [metric for metric in data["metrics"] if metric["id"] in results]
    report = dict(schema="mesh.benchmark.v1", mode=mode, platform=platform.platform(),
                  samples=7, work_model="mesh.work.v1", specialists=results, instrumentation=data,
                  contracts={i: f["workloads"] for i, f in selected.items()})
    verify_report(report, selected)
    if pins:
        # Keep the full family grid for regression validation. An operation
        # selects only the matching case indices within that evidence.
        report["selection"] = dict(operation=args.operation, specialist=args.specialist,
                                   rows=selection_rows(results, selected, pins))
    if fixed:
        report["budget"] = dict(work=fixed[0], bytes=fixed[1])
        report["reach"] = reach(results, sweeps, report.get("selection"))
        print("ID     verified / attempted under fixed limits (all scales and seeds)")
        for identifier, grid in report["reach"].items():
            tally = {}
            for series in grid["series"]:
                counts = tally.setdefault(series["method"], [0, 0])
                counts[0] += sum(p["status"] != "budget" for p in series["points"])
                counts[1] += len(series["points"])
            print(identifier, " ".join(f"{m}={a}/{b}" for m, (a, b) in tally.items()))
    else:
        if mode == "scaling":
            report["curves"] = transitions(results, sweeps, data["metrics"], selected, workload_for,
                                            report.get("selection"))
            print(sum(len(c["observed_switches"]) for c in report["curves"]), "observed timing switches")
        summary(results, report.get("selection"))
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group()
    for name in ("quick", "full", "capacity", "scaling", "workflows", "stress", "registrations"):
        modes.add_argument("--" + name, dest="mode", action="store_const", const=name)
    modes.add_argument("--validated-scale", "--numerical", dest="mode", action="store_const", const="validated-scale")
    modes.add_argument("--reuse", dest="mode", action="store_const", const="workflows")
    parser.set_defaults(mode="quick")
    parser.add_argument("--binary", type=Path, default=Path("build/make/benchmarks/mesh_benchmark"))
    parser.add_argument("--specialist", type=str.upper, metavar="ID")
    parser.add_argument("--operation", help="exact pin or operation in a measured pipeline")
    parser.add_argument("--pins", action="extend", nargs="+", metavar="PIN",
                        help="exact registration implementation IDs")
    parser.add_argument("--precise", action="store_true", help="calibrate batches before measuring")
    parser.add_argument("--timing-profile", choices=REGISTRATION_TIMING_PROFILES,
                        help="registration batch target (default: quick)")
    parser.add_argument("--work-cap", type=int)
    parser.add_argument("--byte-cap", type=int)
    parser.add_argument("--json", type=Path, metavar="FILE")
    parser.add_argument("--time-cap-ns", type=int, help="registration completion deadline per call")
    parser.add_argument("--output-cap", type=int, help="per-registration emitted bytes")
    parser.add_argument("--work-policy", choices=("guaranteed", "incremental"),
                        help="replay prepared registration calls under mesh.work.v2")
    args = parser.parse_args()
    if args.work_policy and args.mode != "registrations":
        parser.error("--work-policy requires --registrations")
    if args.timing_profile and args.mode != "registrations":
        parser.error("--timing-profile requires --registrations")
    if args.pins and args.mode != "registrations":
        parser.error("--pins requires --registrations")
    if args.pins and (args.specialist or args.operation):
        parser.error("--pins cannot be combined with --specialist or --operation")
    if args.mode == "registrations":
        from registrations.report import run
        if args.specialist == "CORE":
            args.specialist = "core"
        if any(x is not None and not 0 < x < 2**64 for x in (args.byte_cap, args.work_cap, args.output_cap, args.time_cap_ns)):
            parser.error("registration budgets must be positive unsigned 64-bit integers")
        args.precise = True
        try:
            run(args, args.json or args.binary.parent / "registrations.json")
        except (OSError, ArithmeticError, KeyError, TypeError, ValueError) as error:
            parser.error(str(error))
        return
    if args.time_cap_ns is not None:
        parser.error("--time-cap-ns requires --registrations")
    if args.output_cap is not None:
        parser.error("--output-cap requires --registrations")
    for cap in (args.work_cap, args.byte_cap):
        if cap is not None and (cap <= 0 or args.mode != "capacity"):
            parser.error("positive work and byte caps require --capacity")
    grid = args.mode in ("quick", "full", "scaling", "capacity")
    if not grid and (args.specialist or args.operation or args.precise):
        parser.error("this suite only supports complete runs with its own timing policy")
    filename = args.mode + ("-" + (args.specialist or "all") if grid else "") + ".json"
    path = args.json or args.binary.parent / filename
    if path.resolve() == args.binary.resolve():
        parser.error("report destination must differ from executable")
    try:
        with tempfile.TemporaryDirectory() as folder:
            directory = Path(folder)
            temporary = directory / filename
            if grid:
                from inventory.catalogue import catalogue
                selected, pins = selected_families(args, catalogue())
                sweeps = {s["id"]: s["sweep"] for s in catalogue_entries()}
                report = measure(args, args.mode, selected, pins, sweeps, directory)
            elif args.mode == "validated-scale":
                from validated_scale import run_scale
                report = run_scale(args.binary, temporary)
            else:
                if args.mode == "workflows":
                    from workflows.report import run
                else:
                    from stress.report import run
                report = run(args.binary, temporary)
            report["provenance"] = provenance(args.binary, sys.argv[1:])
            publish(path, report)
    except (OSError, subprocess.CalledProcessError, ValueError, KeyError, TypeError, ArithmeticError) as error:
        parser.error(str(error))
    print(f"Saved {path}")


if __name__ == "__main__":
    main()
