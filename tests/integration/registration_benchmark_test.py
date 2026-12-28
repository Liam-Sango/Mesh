"""Exercise real pin captures and rejection of missing, stale or corrupted evidence."""
from collections import Counter
import copy
from datetime import timedelta
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
BENCH = ROOT / "benchmarks"
sys.path.insert(0, str(BENCH))
from registrations.analysis import time_comparison
from registrations.recount import verify as verify_recount, verify_enrollment
from registrations.resources import audit, projection, work_attribution
from registrations.contracts import catalogue
from registrations.lifecycle import measure, summarize_case
from registrations.report import BUDGET, GRIDS, GRID_OWNERS, programs, select, validate
from registrations.sources import check_sources
from registrations.work_contracts import check_grid, checked_cases, compare_streams, records
from registrations.compare_pins import compare, read_report, require_alternating

DIRECTORY = Path(sys.argv.pop(1)).resolve()
RUN = [sys.executable, str(BENCH / "run.py"), "--registrations", "--binary", str(DIRECTORY / "mesh_benchmark")]


def legacy_capture(report):
    report.pop("timing_profile")
    for binary in report["binaries"].values():
        binary["clock"].pop("timing_profile")
    for record in report["registrations"].values():
        for source in record["sources"].values():
            for row in source["observations"]:
                row.pop("payload")
                if row["work_model"] == "mesh.work.v1":
                    row["comparison"]["metadata_only"] += row["comparison"].pop("native_payload")


class RecountTests(unittest.TestCase):
    def test_native_run_does_not_inherit_fixture_controls(self):
        from reporting.evidence import native_environment
        leaked = dict(MESH_BENCH_CASE_PIN="stale", MESH_BENCH_SWEEP_WORK="1",
                      MESH_BENCH_WORK_POLICY="incremental", MESH_BENCH_BYTE_CAP="4",
                      MESH_BENCH_SAMPLES="old.jsonl", MESH_BENCH_TIMING_PROFILE="release", PATH="toolchain")
        with patch.dict("os.environ", leaked, clear=True):
            self.assertEqual(native_environment(MESH_BENCH_WORK_POLICY="guaranteed"),
                             dict(PATH="toolchain", MESH_BENCH_WORK_POLICY="guaranteed"))


    def test_fixed_price_is_independent_of_debit_argument(self):
        from registrations.price_build import instrument, Tariff
        rule = {1: Tariff("dense_visit", "6", "6")}
        source = "return dense_visit(ctx, 6);"
        observed = instrument(source, rule)
        self.assertIn("mesh_recount_expected(6)", observed)
        self.assertIn("mesh_api_v2(ctx)", observed)
        self.assertIn("( 6)", observed)
        for bad in ("return visit(ctx, 6);", source + source, source.replace("6", "7"), ""):
            with self.assertRaises(ValueError):
                instrument(bad, rule)

    def test_price_anchors_fail_closed(self):
        from registrations.price_build import instrument, resolve_rules, Tariff
        line = "return dense_visit(ctx,"
        rules = {92: Tariff("dense_visit", "n + n", "2 * n", (0, (line,)))}
        source = "/* moved */\n\n" + line + "\n  2 * n);\n"
        current = resolve_rules(source, rules)
        self.assertEqual(list(current), [3])
        self.assertIn("mesh_recount_expected(n + n)", instrument(source, current))
        for bad in (source * 2, source.replace("visit", "other"), source.replace("2 * n", "3 * n")):
            with self.assertRaises(ValueError):
                instrument(bad, resolve_rules(bad, rules))

    def test_specialist_observer_isolation(self):
        from registrations.price_build import insert_observers, specialist_observers
        path = Path("src/specialists/example.c")
        block = "// before: if (ok)\n// before: charge();\nif (ok) mesh_recount_expected(1);"
        schedule = f"// source: {path}\n\n{block}"
        entries = specialist_observers(schedule)[path]
        text = "if (ok)\n    charge();\n"
        self.assertEqual(insert_observers(text, entries), "if (ok) mesh_recount_expected(1);\n" + text)
        for stale in (text * 2, text.replace("charge", "skip")):
            with self.assertRaises(ValueError):
                insert_observers(stale, entries)
        for bad in ("", block, schedule + "\n\n// source: " + str(path), schedule.replace("expected", "other")):
            with self.assertRaises(ValueError):
                specialist_observers(bad)

    def test_policy_pair_identity(self):
        from registrations.work_contracts import capture_identity
        from registrations.recount import price_stream, PRICES
        row = dict.fromkeys(PRICES, 1)
        row.update(pin="example", variant="small", shape="input", operand_exports=["a"],
                   source="grid", debits="first", operand_fingerprint_scheme="mesh.bench.operand.v1")
        self.assertNotEqual(price_stream([row]), price_stream([dict(row, debits="reordered")]))
        observations = [row]
        report = dict(provenance=dict(library="static"), budget=dict(work=8),
                      binaries=dict(grid=dict(sha256="original")),
                      registrations=dict(example=dict(sources=dict(grid=dict(observations=observations)))))
        for change in (dict(budget=dict(work=9)), dict(provenance=dict(library="other")),
                       dict(binaries=dict(grid=dict(sha256="new")))):
            self.assertNotEqual(capture_identity(report), capture_identity(dict(report, **change)))
        observations.append({})
        with self.assertRaises(ValueError):
            capture_identity(report)

    def test_complete_corpus_cannot_trade_oracles_between_pins(self):
        from registrations.sources import complete_coverage, oracle_counts
        expected = oracle_counts()
        self.assertEqual(set(expected), set(select()))
        self.assertEqual(sum(expected.values()), 1555)
        records = {pin: dict(design=dict(grid="grid"), sources={
            "grid": dict(observations=[1, 2, 3]), "oracle": dict(observations=[0] * n)
        }) for pin, n in expected.items()}
        self.assertTrue(complete_coverage(records))
        first, second = list(records)[:2]
        records[first]["sources"]["oracle"]["observations"].pop()
        records[second]["sources"]["oracle"]["observations"].append(0)
        self.assertFalse(complete_coverage(records))

    def test_enrollment_repricing(self):
        source = "src/registry/modules.c"
        row = dict(pin="example", shape="small", variant="", charged=25, repriced=3, structural=3, unpriced_visits=4,
                   sites=[[source, 10, 3, 18, 6], [source, 13, 1, 1, 1]])
        expected = dict(visits=3, right_edges=1, units=19)
        verify_enrollment(row, expected, [10, 13])
        self.assertEqual(row["unrepriced"], 0)
        for change in (dict(structural=4), dict(structural=2), dict(unpriced_visits=5)):
            with self.assertRaises(ValueError):
                verify_enrollment(dict(row, **change), expected, [10, 13])
        for sites in (row["sites"][:1], [[source, 10, 3, 19, 7], row["sites"][1]]):
            with self.assertRaises(ValueError):
                verify_enrollment(dict(row, sites=sites), expected, [10, 13])

    def test_reject_corrupt_recount(self):
        trial = dict(work_units=12, inner_units=9, peak_reserved=10,
                     reserved_units=10, released_units=1, debit_fingerprint="abc")
        ref = dict(pin="example", variant="", shape="small", operand_exports=["operand"],
                   operand_fingerprint_scheme="fixture", result={}, capacity_witness={"gate_count": 2}, success=trial)
        site = ["example.c", 2, 3, 12, 4]
        row = dict(ref, charged=12, scoped=9, peak=10, issued=10, released=1,
                   debits="abc", opened=1, multiplies=3, divisions=0, shifts=0,
                   linear_limb_ops=0, limb_passes=0, repriced=12, structural=0,
                   structural_visits=0, unpriced_visits=0, sites=[site])
        verify_recount(row, ref)
        for change in (dict(sites=[]), dict(sites=[site, site]), dict(debits="changed"),
                       dict(structural_visits=1), dict(unpriced_visits=1), dict(structural=-1),
                       dict(issued=11), dict(opened=0), dict(repriced=13), dict(repriced=0),
                       dict(operand_exports=[]), dict(capacity_witness={}), dict(success={})):
            with self.subTest(change=change), self.assertRaises(ValueError):
                verify_recount(dict(row, **change), ref)


class LifecycleTests(unittest.TestCase):
    pin = "S23.boolean.box_integral.v1"

    def refusal(self):
        return dict(exit_code=1, stderr="", calls={}, creation_work=[1], contexts=[], phases=[{}],
                    outcomes=[dict(scale="large", stage="pinned", id=self.pin, status=5, resource=10,
                                   work=9, direct=10, scoped=0, reserved=0, broken_proof=False,
                                   work_limit=100, available=90, requested=0, remaining=0, phase="route_search")])

    def test_refusals_require_consistent_diagnostics(self):
        run = self.refusal()
        self.assertEqual(summarize_case(run, self.pin, "large")["outcome"], "pinned_refused")
        for change in (dict(stage="read"), dict(stage="destroy"), dict(status=4, resource=0),
                       dict(status=4, resource=1), dict(reserved=1), dict(broken_proof=True), dict(available=91)):
            with self.subTest(change=change):
                run = self.refusal()
                run["outcomes"][0].update(change)
                self.assertEqual(summarize_case(run, self.pin, "large")["outcome"], "unverified")

        run = self.refusal()
        run["exit_code"] = -6
        self.assertEqual(summarize_case(run, self.pin, "large")["outcome"], "unverified")

    def test_reconcile_isolated_refusals(self):
        cases = []
        for scale in ("small", "medium", "large"):
            run = self.refusal()
            run["outcomes"][0]["scale"] = scale
            cases.append(summarize_case(run, self.pin, scale))
        grid = dict(complete=False, observations_complete=True, hard_failure=False,
                    cases=cases, missing_cases=[], calls={}, contexts=[])
        self.assertEqual(checked_cases(grid, [self.pin]), cases)
        successful = copy.deepcopy(grid)
        successful["calls"] = {self.pin: [9]}
        first = successful["cases"][0]
        first.update(outcome="verified", failure=None, exit_code=0, contexts_destroyed=1)
        first["pinned"].update(status=0, resource=0)
        checked_cases(successful, [self.pin])
        for change in (dict(contexts_destroyed=0), dict(pinned={**first["pinned"], "resource": 1})):
            altered = copy.deepcopy(successful)
            altered["cases"][0].update(change)
            with self.assertRaises(ValueError):
                checked_cases(altered, [self.pin])
        for change in (dict(hard_failure=True), dict(cases=cases[:2]),
                       dict(cases=[cases[0], cases[1], cases[1]]), dict(complete=True)):
            with self.assertRaises(ValueError):
                checked_cases({**grid, **change}, [self.pin])

    def test_isolation_preserves_aggregate_oracle_failures_and_signals(self):
        reruns = [
            dict(exit_code=0, stderr="", calls={self.pin: [9]}, creation_work=[1],
                 contexts=[dict(work=10, direct=10, scoped=0)], phases=[{}],
                 outcomes=[dict(self.refusal()["outcomes"][0], scale=scale, status=0)])
            for scale in ("small", "medium", "large")
        ]
        for exit_code in (-6, 0, 1):
            with self.subTest(exit_code=exit_code):
                aggregate = dict(self.refusal(), exit_code=exit_code, outcomes=[])
                with patch("registrations.lifecycle.capture", side_effect=[aggregate, *reruns]):
                    result = measure(Path(__file__), [self.pin], "guaranteed", None, isolatable=True)
                self.assertTrue(result["observations_complete"])
                self.assertTrue(result["hard_failure"])
                self.assertFalse(result["complete"])


class RegistrationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.folder.cleanup)
        cls.path = Path(cls.folder.name) / "addition.json"
        subprocess.run([*RUN, "--operation", "count.add", "--json", cls.path], check=True)
        cls.report = json.loads(cls.path.read_bytes())

    def test_catalogue_and_selection(self):
        check_sources()
        self.assertEqual(len(select()), 394)
        self.assertEqual(len(select("core")), 3)
        self.assertEqual(len(programs(select())), 90)
        self.assertEqual(len(GRID_OWNERS), 25)
        self.assertEqual(set(GRIDS), {row["specialist"] for row in select().values()})
        self.assertEqual(len(catalogue(select(), GRIDS)), 394)
        self.assertEqual(len(self.report["analysis"]["profiles"]), 4)
        self.assertEqual(len(select("S01", "map.compose")), 2)
        self.assertEqual(len(self.report["registrations"]), 4)
        self.assertEqual(validate(self.report)["references"], 12)
        self.assertEqual(self.report["analysis"]["scaled_pins"], 4)

    def test_exact_pin_group_with_measured_windows(self):
        folder = Path(self.folder.name)
        target, sidecar = folder / "group.json", folder / "group.windows"
        pins = ["S14.relation.endpoint.v1", "S08.add.sparse.v1", "S08.add.left.v1"]
        clock = getattr(time, "CLOCK_MONOTONIC", None)
        if clock is not None:
            sidecar.touch(exist_ok=False)
        env = {"MESH_BENCH_WINDOWS": str(sidecar) if clock is not None else ""}
        before = time.clock_gettime_ns(clock) if clock is not None else None
        with patch.dict("os.environ", env):
            subprocess.run([*RUN, "--pins", pins[0], "--pins", *pins[1:], "--json", target], check=True)
        report = json.loads(target.read_bytes())
        self.assertEqual(report["selection"], dict(owner=None, operation=None, pins=pins))
        self.assertEqual(set(report["registrations"]), set(pins))
        self.assertEqual(validate(report)["references"], 9)

        if clock is not None:
            after = time.clock_gettime_ns(clock)
            windows = [tuple(map(int, line.split())) for line in sidecar.read_text().splitlines()]
            elapsed = Counter(t for record in report["registrations"].values() for data in record["sources"].values()
                              for kind in ("observations", "references") for row in data[kind] for t in row["elapsed_ns"])
            self.assertEqual(Counter(end - start for start, end in windows), elapsed)
            self.assertTrue(all(before <= start <= end <= after for start, end in windows))
            self.assertTrue(all(first[1] <= second[0] for first, second in zip(windows, windows[1:])))

        for invalid in (pins[1:], [*pins, pins[0]], [pins[0], "count.add"], []):
            report["selection"]["pins"] = invalid
            with self.subTest(pins=invalid), self.assertRaises(ValueError):
                validate(report)

    def test_invalid_pin_group_cli(self):
        pin = "S08.add.sparse.v1"
        for flags, error in ((["--pins", pin, pin], "duplicate pin"),
                             (["--pins", pin, "--pins", pin], "duplicate pin"),
                             (["--pins", "count.add"], "unknown registration pins"),
                             (["--pins", pin, "--operation", pin], "cannot be combined")):
            with self.subTest(flags=flags):
                result = subprocess.run([*RUN, *flags, "--json", self.path], capture_output=True, text=True)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(error, result.stderr)
                self.assertEqual(json.loads(self.path.read_bytes()), self.report)

    def test_window_sidecar_does_not_overwrite_or_mix_evidence(self):
        target = Path(self.folder.name) / "additional.json"
        for path in (target, self.path):
            with self.subTest(sidecar=path), patch.dict("os.environ", {"MESH_BENCH_WINDOWS": str(path)}):
                result = subprocess.run([*RUN, "--pins", "S08.add.sparse.v1", "--json", target],
                                        capture_output=True, text=True)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("MESH_BENCH_WINDOWS", result.stderr)
                self.assertFalse(target.exists())
                self.assertEqual(json.loads(self.path.read_bytes()), self.report)

    def test_lifecycle_evidence(self):
        grid = dict(sha256="a" * 64, complete=True, exit_code=0,
                    calls={"pin": [1, 2, 3]}, creation_work=[0],
                    contexts=[dict(work=6, direct=4, scoped=2)])
        check_grid(grid, ["pin"], grid["sha256"])
        for change in (dict(sha256="b" * 64), dict(calls={"pin": [1, 2]}),
                       dict(contexts=[dict(work=6, direct=4, scoped=1)]),
                       dict(creation_work=[]), dict(complete=False)):
            with self.assertRaises(ValueError):
                check_grid({**grid, **change}, ["pin"], grid["sha256"])

    def test_stream_parity(self):
        row = dict(source="grid", shape="key", variant="large", charged=5,
                   comparison={"canonical": 1}, debit_fingerprint="a" * 16)
        observed = {policy: dict(grid_call_work=[1, 2, 3], prepared=[dict(row)])
                    for policy in ("guaranteed", "incremental")}
        compare_streams(observed)
        for key, change in (("charged", 6), ("debit_fingerprint", "b" * 16), ("variant", "small")):
            altered = copy.deepcopy(observed)
            altered["incremental"]["prepared"][0][key] = change
            with self.assertRaises(ValueError):
                compare_streams(altered)

    def test_v2_enrollment(self):
        registry = select()
        enrolled = list(records())
        self.assertEqual([row["implementation"] for row in enrolled], sorted(registry))
        self.assertEqual({row["dispatch"]["slot"] for row in enrolled}, set(range(394)))
        for row in enrolled:
            cost = row["enrollment"]
            self.assertEqual(cost["units"], 6 * cost["visits"] + cost["right_edges"])
            self.assertLessEqual(cost["visits"], 9)
            self.assertTrue((ROOT / row["dispatch"]["source"]).is_file())
            pin = row["implementation"]
            self.assertTrue(all((ROOT / note).is_file() for note in row["bound_notes"]))
            self.assertGreaterEqual(len(row["bound_notes"]), 3)
            self.assertEqual(row["version"], 2)
            self.assertEqual(set(row["policies"]), {"incremental", "guaranteed"})
            self.assertEqual(row["oracle"], registry[pin]["contract_evidence"])
            self.assertEqual(row["comparison"]["grid"], GRIDS[registry[pin]["specialist"]])
            for field in ("pricing", "phases", "capacity", "cleanup", "external_effects", "proof_dependencies"):
                self.assertTrue(row[field], (pin, field))

    def test_accounting_pair_order(self):
        a = [dict(stamp=t) for t in (1, 4, 5, 8)]
        b = [dict(stamp=t) for t in (2, 3, 6, 7)]
        require_alternating(a, b)
        require_alternating(b, a)
        for invalid in (b[:3], list(reversed(b)), [*b[:3], dict(stamp=9)]):
            with self.assertRaises(ValueError):
                require_alternating(a, invalid)

    def test_incremental_refusal_sweep(self):
        pin = "S08.add.sparse.v1"
        baseline = Path(self.folder.name) / "phase-input.json"
        output = Path(self.folder.name) / "phase-result.json"
        subprocess.run([*RUN, "--operation", pin, "--work-policy", "incremental",
                        "--json", baseline], check=True)
        command = [sys.executable, str(BENCH / "registrations/phase_sweep.py"), str(DIRECTORY),
                   "--baseline", str(baseline), "--operation", pin, "--json", str(output)]
        subprocess.run(command, check=True)
        sweep = json.loads(output.read_bytes())
        self.assertTrue(sweep["passed"])
        counts = sweep["counts"]
        self.assertGreater(counts["eligible_gates"], 0)
        self.assertEqual(counts["eligible_gates"], counts["passed_gates"])
        self.assertEqual(counts["expected"], counts["observed"])
        damaged = json.loads(baseline.read_bytes())
        damaged["binaries"]["counts"]["sha256"] = "0" * 64
        baseline.write_text(json.dumps(damaged))
        self.assertNotEqual(subprocess.run(command, capture_output=True).returncode, 0)

    def test_v2_prepared_replays(self):
        pin = "S08.add.sparse.v1"
        reports = {}
        for policy in ("guaranteed", "incremental"):
            path = Path(self.folder.name) / f"{policy}.json"
            subprocess.run([*RUN, "--operation", pin, "--work-policy", policy,
                            "--work-cap", "1", "--json", path], check=True)
            report = reports[policy] = json.loads(path.read_bytes())
            result = audit(report, report)
            self.assertEqual(result["work_model"], "mesh.work.v2")
            self.assertEqual(result["work_policy"], policy)
            self.assertEqual(result["baseline_comparison"]["changes"], [])
            for field, value in (("gate_count", 0), ("committed", -1), ("required", 0),
                                 ("gate", "foreign"), ("node", True)):
                damaged = copy.deepcopy(report)
                point = damaged["registrations"][pin]["sources"]["counts"]["observations"][0]
                point["capacity_witness"][field] = value
                with self.assertRaises(ValueError):
                    validate(damaged)
            for field in ("metadata_only", "operand_exports", "phase"):
                damaged = copy.deepcopy(report)
                point = damaged["registrations"][pin]["sources"]["counts"]["observations"][0]
                if field == "metadata_only":
                    point["comparison"][field] = 1
                elif field == "phase":
                    point["capacity_witness"][field] = "different phase"
                else:
                    point[field][0] = None
                with self.assertRaises(ValueError):
                    validate(damaged)
            # A matching shape may conceal a different input or charge path.
            for reason in ("operand_exports_changed", "debit_stream_changed", "operand_scheme_changed"):
                changed = copy.deepcopy(report)
                row = changed["registrations"][pin]["sources"]["counts"]["observations"][0]
                if reason == "operand_scheme_changed":
                    self.assertEqual(row.pop("operand_fingerprint_scheme"), "mesh.bench.operand.v1")
                    row["comparison"]["metadata_only"] += row["comparison"].pop("native_payload")
                    row.pop("capacity_witness")
                    with self.assertRaisesRegex(ValueError, "invalid operand export evidence"):
                        validate(changed)
                    legacy_capture(changed)
                elif reason == "operand_exports_changed":
                    row["operand_exports"][0] = "0123456789abcdef"
                    with self.assertRaisesRegex(ValueError, "invalid payload fingerprints"):
                        validate(changed)
                    row["payload"]["inputs"][0] = row["operand_exports"][0]
                else:
                    for trial in row.values():
                        if isinstance(trial, dict) and "debit_fingerprint" in trial:
                            trial["debit_fingerprint"] = "fedcba9876543210"
                paired = audit(changed, report)["baseline_comparison"]
                self.assertIn(reason, [item["reason"] for item in paired["excluded"]])
                self.assertEqual(paired["changes"], [])
            self.assertEqual(result["overview"]["measured_output_only"], {"ok": result["fixtures"]})
            profile = result["overview"]["profiles"]["constrained"]
            self.assertEqual(profile["failed"], result["fixtures"])
            self.assertEqual(profile["attempted"], profile["prepared"])
            for row in result["rows"]:
                self.assertEqual(row["direct_units"] + row["inner_units"], row["work"])
                self.assertEqual(row["inner_units"] + row["released_units"], row["reserved_units"])
                self.assertEqual(row["refusals"]["work_only"]["resource"], "work")
                self.assertEqual(row["refusals"]["byte_refusal"]["resource"], "live_memory")
                self.assertEqual(row["work_admission_gap"], row["admitted_work"] - row["work"])
            for trial, field, value in (("work_refusal", "resource", 2), ("byte_refusal", "requested", 0),
                                        ("output_only", "broken_proof", True), ("success", "saturated", True),
                                        ("work_only", "direct_units", 123), ("fixed", "node", -1),
                                        ("byte_admission", "released_units", -1), ("success", "resource", 1)):
                damaged = copy.deepcopy(report)
                point = damaged["registrations"][pin]["sources"]["counts"]["observations"][0]
                point[trial][field] = value
                with self.subTest(policy=policy, field=field), self.assertRaises(ValueError):
                    validate(damaged, generating=True)
            for field in ("output_only", "work_policy", "work_model"):
                damaged = copy.deepcopy(report)
                point = damaged["registrations"][pin]["sources"]["counts"]["observations"][0]
                if field == "work_model":
                    point[field] = "mesh.work.v1"
                else:
                    del point[field]
                with self.subTest(policy=policy, field=field), self.assertRaises(ValueError):
                    validate(damaged, generating=True)
        for baseline in (self.report, reports["incremental"]):
            with self.assertRaisesRegex(ValueError, "incompatible work models or policies"):
                audit(reports["guaranteed"], baseline)

    def test_resource_audit(self):
        result = audit(self.report)
        self.assertEqual(result["registrations"], 4)
        self.assertEqual(result["fixtures"], validate(self.report)["observations"])
        self.assertFalse(result["coverage"]["complete"])
        self.assertEqual(result["coverage"]["available_registrations"], 394)
        self.assertEqual(result["workloads"]["operation"]["count.add"]["fixtures"], result["fixtures"])
        profiles = result["overview"]["profiles"]
        self.assertEqual(profiles["constrained"]["limits"]["live_scope"], "increment_above_resident")
        self.assertEqual(profiles["default"]["limits"]["bytes"], 256 << 20)
        self.assertEqual(profiles["high_capacity"]["limits"]["work"], 1_000_000_000)
        self.assertEqual(profiles["constrained"]["measured_agreements"], result["fixtures"])
        self.assertEqual(result["summary"]["grid"]["fits"], 12)
        self.assertEqual({row["kind"] for row in result["rows"]}, {"oracle", "grid"})
        gaps = [row["gap_bytes"] for row in result["rows"]]
        self.assertEqual(gaps, sorted(gaps, reverse=True))
        for row in result["rows"]:
            self.assertEqual(row["gap_bytes"], row["admitted_extra_bytes"] - row["peak_extra_bytes"])
        for label in ("work_admission", "byte_admission", "fixed", "work_only", "default_budget", "high_capacity"):
            corrupted = copy.deepcopy(self.report)
            row = corrupted["registrations"]["S08.add.sparse.v1"]["sources"]["counts"]["observations"][0]
            self.assertEqual(row[label]["status"], "ok")
            row[label]["alloc_calls"] += 1
            with self.assertRaisesRegex(ValueError, "replay changed resource usage"):
                audit(corrupted)

    def test_resource_attribution_and_baseline(self):
        point = dict(work=19, admitted_work=23, baseline_live_bytes=9, peak_extra_bytes=8,
                     admitted_extra_bytes=11, output_bytes=3)
        limits = dict(work=20, bytes=17, output=2, live_scope="total")
        self.assertEqual(projection(point, limits),
                         dict(fits=False, blockers=["work_admission", "live_admission", "output_charge"]))
        self.assertTrue(projection(point, dict(limits, work=23, bytes=11, output=3,
                                              live_scope="increment_above_resident"))["fits"])
        self.assertEqual(work_attribution(dict(work_units=19, reserved_units=12, inner_units=8)),
                         dict(direct_units=7, reserved_units=12, inner_units=8, unspent_units=4))
        self.assertIsNone(work_attribution(dict(work_units=19))["direct_units"])

        baseline = copy.deepcopy(self.report)
        row = baseline["registrations"]["S08.add.sparse.v1"]["sources"]["counts"]["observations"][0]
        for label in ("success", "work_admission", "byte_admission", "fixed",
                      "work_only", "default_budget", "high_capacity"):
            if label in row and row[label]["status"] == "ok":
                row[label]["alloc_calls"] += 1
        validate(baseline, generating=True)
        result = audit(self.report, baseline)
        comparison = result["baseline_comparison"]
        self.assertEqual(comparison["matched_fixtures"], result["fixtures"])
        self.assertEqual(comparison["matched_registrations"], result["registrations"])
        self.assertEqual(comparison["baseline_only"], [])
        self.assertEqual(comparison["candidate_only"], [])
        self.assertEqual(comparison["delta_counts"]["allocations"], 1)
        self.assertEqual(len(comparison["changes"]), 1)
        self.assertEqual(comparison["changes"][0]["deltas"], {"allocations": -1})

    def test_legacy_resource_baseline(self):
        legacy = copy.deepcopy(self.report)
        for record in legacy["registrations"].values():
            for data in record["sources"].values():
                for row in data["observations"]:
                    for key in ("work_only", "default_budget", "high_capacity"):
                        del row[key]
                    for key in ("success", "fixed", "work_admission", "work_refusal", "byte_admission", "byte_refusal"):
                        del row[key]["reserved_units"], row[key]["inner_units"]
        with self.assertRaisesRegex(ValueError, "incomplete accounting"):
            validate(legacy)
        legacy_capture(legacy)
        old = audit(legacy)
        self.assertEqual(old["overview"]["work_attribution"]["missing"], old["fixtures"])
        self.assertEqual(old["overview"]["measured_work_only"], {"unobserved": old["fixtures"]})
        paired = audit(self.report, legacy)["baseline_comparison"]
        self.assertEqual(paired["changes"], [])
        self.assertEqual(paired["profiles"]["constrained"]["measured_pairs"], old["fixtures"])
        self.assertEqual(paired["profiles"]["default"]["measured_pairs"], 0)
        row = legacy["registrations"]["S08.add.sparse.v1"]["sources"]["counts"]["observations"][0]
        row["fixed"].update(reserved_units=0, inner_units=0)
        with self.assertRaisesRegex(ValueError, "incomplete accounting"):
            validate(legacy)

    def test_partial_resource_diagnostics(self):
        for field in ("work_only", "default_budget", "high_capacity", "inner_units", "reserved_units"):
            report = copy.deepcopy(self.report)
            row = report["registrations"]["S08.add.sparse.v1"]["sources"]["counts"]["observations"][0]
            if field.endswith("_units"):
                del row["work_refusal"][field]
            else:
                del row[field]
            with self.subTest(field=field), self.assertRaises(ValueError):
                validate(report)

    def test_structured_admission(self):
        # Exercise both classes of fixture. The widest Walsh expansion is
        # in the symbolic oracle, outside the three-size comparison grid.
        for owner, pins in (("S18", ("S18.tt.multiply.v1", "S18.tt.condition.v1")),
                            ("S21", ("S21.csr.compose.v1", "S21.csr.apply.v1")),
                            ("S24", ("B08.walsh.boolean.v1",))):
            with self.subTest(owner=owner):
                path = Path(self.folder.name) / f"{owner}.json"
                subprocess.run([*RUN, "--specialist", owner, "--byte-cap", str(1 << 20),
                                "--json", path], check=True)
                report = json.loads(path.read_bytes())
                result = audit(report)
                comparisons = [row["comparison"] for record in report["registrations"].values()
                               for source in record["sources"].values() for row in source["observations"]]
                self.assertTrue(all(c["metadata_only"] == 0 for c in comparisons))
                if owner == "S18":
                    self.assertTrue(any(c["native_payload"] for c in comparisons))
                    comparisons[0]["metadata_only"] = 1
                    with self.assertRaisesRegex(ValueError, "incomplete typed replay"):
                        validate(report)
                for pin in pins:
                    cases = [r for r in result["rows"] if r["pin"] == pin]
                    self.assertEqual(sum(r["kind"] == "grid" for r in cases), 3)
                    self.assertTrue(any(r["kind"] == "oracle" for r in cases))
                    self.assertEqual([r for r in cases if r["memory"] != "fits"], [])

    def test_admission_only_refusal(self):
        # Replay at a measured peak that falls short of its admission bound.
        path = Path(self.folder.name) / "fitting-peak.json"
        row = next(r for r in audit(self.report)["rows"] if r["gap_bytes"] and r["kind"] == "grid")
        subprocess.run([*RUN, "--operation", row["pin"], "--byte-cap", str(row["peak_extra_bytes"]),
                        "--json", path], check=True)
        repeated = audit(json.loads(path.read_bytes()))
        point = next(r for r in repeated["rows"] if r["shape"] == row["shape"] and r["kind"] == "grid")
        self.assertEqual(point["memory"], "admission_only_refusal")

    def test_width_comparison(self):
        # Identical alternate fingerprints and input widths require full hashes.
        report = copy.deepcopy(self.report)
        rows = report["registrations"]["S08.add.sparse.v1"]["sources"]["counts"]["observations"]
        rows[1]["width_independent_shape"] = rows[0]["width_independent_shape"]
        for a, b in zip(rows[0]["inputs"], rows[1]["inputs"]):
            b["coefficient_bits_upper"] = a["coefficient_bits_upper"]
        path = Path(self.folder.name) / "widths.json"
        path.write_text(json.dumps(report))
        paired = read_report(path, compare_widths=True)
        for row in rows[:2]:
            self.assertIn((row["pin"], "counts", row["shape"]), paired["fixtures"])
        key = (rows[2]["pin"], "counts", rows[2]["width_independent_shape"])
        self.assertIn(key, paired["fixtures"])
        self.assertEqual(paired["resources"][key]["result_width"], rows[2]["result"]["coefficient_bits_upper"])
        self.assertNotIn("coefficient_bits_upper", paired["fixtures"][key]["result"])
        rows[1]["inputs"][0]["coefficient_bits_upper"] += 1
        path.write_text(json.dumps(report))
        distinct = read_report(path, compare_widths=True)
        group = [fixture for (pin, source, _), fixture in distinct["fixtures"].items()
                 if pin == rows[0]["pin"] and source == "counts" and fixture["variant"] != rows[2]["variant"]]
        self.assertEqual(len(group), 2)
        for fixture in group:
            self.assertIn("coefficient_bits_upper", fixture["inputs"][0])
            self.assertNotIn("coefficient_bits_upper", fixture["result"])
        rows[0].pop("width_independent_shape")
        path.write_text(json.dumps(report))
        read_report(path)
        with self.assertRaisesRegex(ValueError, "recapture"):
            read_report(path, compare_widths=True)

    def test_isolated_cap_and_core(self):
        target = Path(self.folder.name) / "core.json"
        subprocess.run([*RUN, "--specialist", "core", "--operation", "mesh.vector.contract.v1",
                        "--work-cap", "1", "--byte-cap", "1", "--output-cap", "1", "--json", target], check=True)
        report = json.loads(target.read_bytes())
        summary = validate(report)
        self.assertEqual(summary["fixed"][BUDGET], summary["observations"])
        self.assertEqual(audit(report)["summary"]["grid"]["peak_exceeds_cap"], 3)
        self.assertEqual(summary["references"], 3)
        grid = report["analysis"]["profiles"]["mesh.vector.contract.v1"]["grid"]
        for method in ("reference", "mesh"):
            self.assertIsNone(grid["capacity"][method]["memory_fit"]["largest_fit"])
            self.assertEqual(grid["capacity"][method]["deadline_fit"]["first_miss"], "small")

    def test_context_and_deadline(self):
        target = Path(self.folder.name) / "endpoint.json"
        subprocess.run([*RUN, "--operation", "S14.relation.endpoint.v1",
                        "--time-cap-ns", "1", "--json", target], check=True)
        report = json.loads(target.read_bytes())
        self.assertEqual(validate(report)["references"], 3)
        profile = report["analysis"]["profiles"]["S14.relation.endpoint.v1"]
        self.assertEqual(profile["grid"]["kind"], "context")
        self.assertEqual(report["budget"]["time_ns"], 1)
        for sample in profile["grid"]["samples"]:
            for method in ("mesh", "reference"):
                trial = sample[method]
                self.assertTrue(trial["memory_fit"])
                self.assertEqual(trial["deadline_fit"], trial["duration_ns"] <= 1)

    def test_enclosure_coverage(self):
        target = Path(self.folder.name) / "bounds.json"
        pin = "S02.moments.v1"
        subprocess.run([*RUN, "--operation", pin, "--json", target], check=True)
        report = json.loads(target.read_bytes())
        validate(report)
        profile = report["analysis"]["profiles"][pin]
        for sample in profile["grid"]["samples"]:
            self.assertEqual(sample["verification"]["interval_count"], 2)
            self.assertGreaterEqual(sample["verification"]["maximum_width"], 0)
        record = report["registrations"][pin]["sources"]["probability_grid"]
        record["observations"][0]["enclosures"][0] = [1, 0]
        with self.assertRaisesRegex(ValueError, "invalid enclosure data"):
            validate(report, generating=True)

    def test_uncertainty(self):
        base = dict(median_ns=120, mad_ns=2, near_clock_floor=False)
        self.assertEqual(time_comparison(base, base), (1.0, "overlap"))
        self.assertEqual(time_comparison(base, dict(base, median_ns=240)), (2.0, "mesh"))
        self.assertEqual(time_comparison(base, dict(base, median_ns=60)), (0.5, "reference"))
        self.assertEqual(time_comparison(base, dict(base, near_clock_floor=True)), (None, "clock_floor"))

    def test_reject_changed_design_even_when_regenerating_analysis(self):
        for field in ("method", "scope", "axis", "size", "reference_bytes", "memory_trial",
                      "phases", "memory_limit", "duplicate", "domain", "guarantee", "admission",
                      "payload_and_trial", "dense_words", "unexpected_dimension", "nonintegral_trial",
                      "swapped_scales"):
            report = copy.deepcopy(self.report)
            refs = report["registrations"]["S08.add.sparse.v1"]["sources"]["counts"]["references"]
            ref = refs[0]
            measurement = report["registrations"]["S08.add.sparse.v1"]["sources"]["counts"]["observations"][0]
            if field in ("domain", "guarantee"):
                measurement["result"][field] ^= 1
            elif field == "admission":
                trial = measurement["memory_trial"]
                trial["executed"] = not trial["executed"]
            elif field == "phases":
                report["binaries"]["counts"]["phases"]["imports"][0] = 0
            elif field == "memory_trial":
                ref[field]["executed"] = not ref[field]["executed"]
            elif field == "memory_limit":
                ref["memory_trial"]["limit"] += 1
            elif field == "duplicate":
                refs.append(copy.deepcopy(ref))
            elif field == "payload_and_trial":
                ref["reference_bytes"] += 1
                ref["memory_trial"]["bytes"] = ref["reference_bytes"]
            elif field == "nonintegral_trial":
                ref["memory_trial"]["bytes"] = float(ref["reference_bytes"])
            elif field == "unexpected_dimension":
                ref["unchecked_cells"] = 4
            elif field == "swapped_scales":
                points = report["registrations"]["S08.add.sparse.v1"]["sources"]["counts"]["observations"]
                points[0]["variant"], points[1]["variant"] = points[1]["variant"], points[0]["variant"]
            elif field in ("size", "reference_bytes", "dense_words"):
                ref[field] += 1
            else:
                ref[field] += "_changed"
            with self.subTest(field=field), self.assertRaises(ValueError):
                validate(report, generating=True)

    def test_scale_order_without_layout_checks(self):
        pin = "S02.moments.v1"
        path = Path(self.folder.name) / "moments.json"
        subprocess.run([*RUN, "--operation", pin, "--json", path], check=True)
        original = json.loads(path.read_bytes())
        for field, label in (("observations", "variant"), ("references", "scale")):
            changed = copy.deepcopy(original)
            rows = changed["registrations"][pin]["sources"]["probability_grid"][field]
            rows[0][label], rows[1][label] = rows[1][label], rows[0][label]
            with self.assertRaisesRegex(ValueError, "reordered scale grid"):
                validate(changed, generating=True)

    def test_reject_spurious_oracle_evidence(self):
        for change in ("duplicate", "foreign_source", "unmeasured_domains", "false_variant"):
            report = copy.deepcopy(self.report)
            data = report["registrations"]["S08.add.sparse.v1"]["sources"]["count_scaling_test"]
            extra = copy.deepcopy(data["receipts"][0])
            if change == "foreign_source":
                extra["ctest"] = "counts"
            elif change == "unmeasured_domains":
                extra["result_domain"] = 8
            elif change == "false_variant":
                data["observations"][0]["variant"] = False
            if change != "false_variant":
                data["receipts"].append(extra)
            with self.subTest(change=change), self.assertRaises(ValueError):
                validate(report, generating=True)

    def test_corruption(self):
        for key in ("selection", "clock", "source", "domain", "receipts", "timing", "benchmark", "budget",
                    "admission", "refusal", "reference", "grid", "summary", "peak", "comparison",
                    "result_format", "platform", "provenance", "runner", "utc", "clock_name", "clock_type", "target"):
            report = copy.deepcopy(self.report)
            record = report["registrations"]["S08.add.sparse.v1"]
            data = record["sources"]["count_scaling_test"]
            row = data["observations"][0]
            grid = record["sources"]["counts"]
            if key == "selection":
                report["selection"]["operation"] = None
            elif key == "clock":
                report["binaries"]["counts"]["clock"]["resolution_ns"] = 0
            elif key in ("platform", "provenance"):
                report.pop(key)
            elif key == "runner":
                report["provenance"]["runner_sha256"] = "invalid"
            elif key == "utc":
                report["provenance"]["utc"] = "2026-01-01T00:00:00"
            elif key == "clock_name":
                report["binaries"]["counts"]["clock"].pop("clock")
            elif key == "clock_type":
                report["binaries"]["counts"]["clock"]["type"] = "metric"
            elif key == "target":
                report["binaries"]["counts"]["clock"]["target_batch_ns"] += 1
            elif key == "result_format":
                row["result"]["format"] = "tuple@1"
            elif key == "source":
                record["sources"].pop("counts")
            elif key == "domain":
                for point in data["observations"]:
                    point["result"]["domain"] = 7
            elif key == "receipts":
                data["receipts"].clear()
            elif key == "timing":
                row["iterations"].pop()
            elif key == "benchmark":
                row["pin"] = "S08.add.left.v1"
            elif key == "budget":
                row["fixed"]["work_limit"] += 1
            elif key == "admission":
                row["work_admission"]["work_limit"] += 1
            elif key == "refusal":
                row["byte_refusal"]["status"] = "ok"
            elif key == "reference":
                grid["references"][0]["scale"] = grid["references"][1]["scale"]
            elif key == "grid":
                grid["observations"].pop()
            elif key == "summary":
                report["analysis"]["scaled_pins"] = 0
            elif key == "peak":
                row["success"]["peak_bytes"] = 0
            else:
                row["comparison"].clear()
            with self.subTest(key=key), self.assertRaises(ValueError):
                validate(report)

    def test_reference_batch_calibration(self):
        for iterations in ([1] * 6 + [2], [3] * 7, [8192] * 7, [131072] * 7):
            report = copy.deepcopy(self.report)
            ref = report["registrations"]["S08.add.sparse.v1"]["sources"]["counts"]["references"][0]
            ref["iterations"] = iterations
            with self.subTest(iterations=iterations), self.assertRaisesRegex(ValueError, "invalid sample vector"):
                validate(report)

    def test_registration_timing_profiles(self):
        pin = "S08.add.sparse.v1"
        path = Path(self.folder.name) / "timing-profile.json"
        for profile, target, limit in (("quick", 50_000, 4096), ("standard", 1_000_000, 131_072),
                                       ("precise", 5_000_000, 524_288), ("release", 10_000_000, 1_048_576)):
            with self.subTest(profile=profile):
                if profile == "quick":
                    report = copy.deepcopy(self.report)
                else:
                    subprocess.run([*RUN, "--operation", pin, "--timing-profile", profile, "--json", path],
                                   check=True)
                    report = json.loads(path.read_bytes())
                self.assertEqual(report["timing_profile"], profile)
                for data in report["binaries"].values():
                    clock = data["clock"]
                    self.assertEqual(clock["timing_profile"], profile)
                    self.assertEqual(clock["target_batch_ns"],
                                     max(target, 100 * max(clock["resolution_ns"], clock["read_overhead_ns"])))
                    self.assertEqual(clock["max_batch"], limit)
                validate(report)
                report["binaries"]["counts"]["clock"]["timing_profile"] = "mismatch"
                with self.assertRaisesRegex(ValueError, "incorrect clock timing profile"):
                    validate(report)

        legacy = copy.deepcopy(self.report)
        legacy_capture(legacy)
        validate(legacy)

        result = subprocess.run([sys.executable, str(BENCH / "run.py"), "--timing-profile", "standard"],
                                capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("--timing-profile requires --registrations", result.stderr)

    def test_paired_decisions(self):
        # Inject deterministic samples after decoding to avoid testing host jitter.
        original = read_report(self.path)

        def capture(index, cost):
            item = copy.deepcopy(original)
            item["stamp"] += timedelta(seconds=index)
            for sample in item["samples"].values():
                sample.update(elapsed_ns=[cost + index] * 7, iterations=[1] * 7,
                              median_ns=cost + index, mad_ns=0, near_clock_floor=False,
                              floor_ns_per_job=1)
            return item

        base = [capture(1, 10000), capture(2, 10000)]
        after = [capture(3, 10000), capture(4, 10000)]
        self.assertEqual(compare(base, after)["status"], "passed")
        for field, value in (("work_policy", "incremental"), ("work_model", "mesh.work.v2")):
            mixed = copy.deepcopy(after)
            mixed[0]["report"][field] = value
            with self.assertRaisesRegex(ValueError, "differing"):
                compare(base, mixed)
        recycled = copy.deepcopy(after)
        for key in base[0]["samples"]:
            if key[-1] == "pinned":
                recycled[0]["samples"][key] = base[0]["samples"][key]
        with self.assertRaisesRegex(ValueError, "repeated sample vectors for pinned"):
            compare(base, recycled)
        slow = [capture(5, 20000), capture(6, 20000)]
        self.assertEqual(compare(base, slow)["status"], "regression")
        slow[0]["report"]["provenance"]["library"] = "a" * 64
        with self.assertRaisesRegex(ValueError, "mixes build identities"):
            compare(base, slow)

        original = read_report(self.path, compare_widths=True)
        base = [capture(1, 10000), capture(2, 10000)]
        after = [capture(3, 10000), capture(4, 10000)]
        key = next(key for key in original["resources"] if key[1] == "counts")
        for item in after:
            item["resources"][key]["full_shape"] = "1234567890abcdef"
        with self.assertRaisesRegex(ValueError, "unexplained shape"):
            compare(base, after)
        for item in after:
            item["resources"][key]["input_widths"][0] += 1
        result = compare(base, after)
        self.assertEqual(len(result["resource_changes"]), 2)
        self.assertIn("input_widths", result["resource_changes"][0]["fields"])
        after[1]["resources"][key]["result_width"] += 1
        with self.assertRaisesRegex(ValueError, "unstable shape"):
            compare(base, after)

    def test_capture_reuse(self):
        capture = read_report(self.path)
        with self.assertRaises(ValueError):
            compare([capture, capture], [capture, capture])

    def test_failed_selection_preserves_report(self):
        before = self.path.read_bytes()
        result = subprocess.run([*RUN, "--operation", "missing", "--json", self.path], stderr=subprocess.PIPE)
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(self.path.read_bytes(), before)


if __name__ == "__main__":
    unittest.main()
