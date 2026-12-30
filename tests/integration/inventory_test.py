"""Check the published catalogue and keep migration checks for earlier inventory formats."""
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools'))
from mesh_inventory import (CAPABILITIES, PRIMARY_INPUTS, WAVE_BY_ID, catalogue_entries, generated_files,
                            reference_inputs, required_ids, validate)
import mesh_registration_checks as replay
import mesh_test_inventory as selection
from mesh_route_index import stable_pivot
from check_layout import check_storage
from run_test_profile import source_counts, specialist_coverage
from mesh_verification import CASES, verify_selection


class FocusedProfileTest(unittest.TestCase):
    def test_profile_membership(self):
        for profile, cases in CASES.items():
            with self.subTest(profile=profile):
                self.assertEqual(len(cases), len(set(cases)))
                lines = [f"Test #{i}: {case} .... Passed 0.01 sec" for i, case in enumerate(cases, 1)]
                log = "\n".join(lines)
                if "registry_examples" in cases:
                    with self.assertRaisesRegex(ValueError, "Incomplete specialist"):
                        verify_selection(log, cases)
                    log += "\n1: 100 specialist contracts passed independent checks"
                verify_selection(log, cases)
                with self.assertRaisesRegex(ValueError, "observed passing"):
                    verify_selection(log.replace("Passed", "Skipped", 1), cases)
                with self.assertRaisesRegex(ValueError, "observed passing"):
                    verify_selection(log + "\n" + lines[0], cases)


class StorageBoundaryTest(unittest.TestCase):
    def test_runtime_allocator_boundary(self):
        for name in ('src/planner/compile.c', 'include/internal/core/numeric.h'):
            for call in ('malloc(n)', 'calloc(1, n)', 'a->alloc(u, n)', 'a.free(u, p)', 'realloc(p, n)'):
                with self.subTest(name=name, call=call), self.assertRaisesRegex(ValueError, 'runtime allocator'):
                    check_storage(name, call)
            check_storage(name, '/* malloc(n) */ f("free(p)"); // (void **)')
            check_storage(name, 'cells = mesh_api_alloc_storage(ctx, bytes, &status);')
        check_storage('src/api/context.c', 'return malloc(bytes);')
        with self.assertRaisesRegex(ValueError, 'typed pointers'):
            check_storage('src/core/core.c', 'mesh_api_alloc(c, n, (void * *) &cells);')



class CoverageSourceTest(unittest.TestCase):
    def test_primary_line_counts(self):
        report = """        -:    0:Source:src/specialists/example.c
        -:    1:/* source */
       12:    2:run();
branch 0 taken 12
call 0 returned 12
       1*:    3:case 1: break;
    #####:    4:miss();
    =====:    5:cleanup();"""
        self.assertEqual(source_counts(report), {"executable_lines": 4, "executed_lines": 2})
        with self.assertRaisesRegex(ValueError, "Unexpected gcov counter"):
            source_counts("unreadable: 42: execute();")

    @patch("mesh_inventory.catalogue_entries", return_value=[{"id": "S01", "kernel": "legacy/s01.c"}])
    def test_require_one_executed_primary_report(self, _catalogue):
        group = {"verified": ["S01.example.v1"], "unavailable": []}
        with TemporaryDirectory() as temp:
            build = Path(temp)
            directory = build / "coverage"
            dest = directory / "src/specialists/legacy/s01.c"
            dest.mkdir(parents=True)
            matrix = {"specialist_memory_coverage": {"S01": group}, "core_memory_coverage": {}}
            (build / "matrix.json").write_text(json.dumps(matrix), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "Expected one primary"):
                specialist_coverage(build, directory)
            report = dest / "s01.c.gcov"
            report.write_text("#####: 1: execute();", encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "no primary source execution"):
                specialist_coverage(build, directory)
            report.write_text("1: 1: execute();", encoding="utf-8")
            specialist_coverage(build, directory)
            data = json.loads((build / "specialist-coverage.json").read_text(encoding="utf-8"))
            self.assertEqual(data["specialists"]["S01"]["executed_lines"], 1)
            (dest / "other#s01.c.gcov").touch()
            with self.assertRaisesRegex(ValueError, "Expected one primary"):
                specialist_coverage(build, directory)


class CTestSummaryTest(unittest.TestCase):
    def test_passing_summaries(self):
        for middle in ("", ", 0 tests failed"):
            summary = f"100% tests passed{middle} out of 272"
            self.assertEqual(replay.passing_test_count(f"log\n{summary}\r\ntimes"), 272)
        for invalid in ("", "99% tests passed out of 272", "100% tests passed out of 0",
                        "100% tests passed, 1 tests failed out of 272",
                        "100% tests passed out of 2\n100% tests passed out of 2"):
            self.assertEqual(replay.passing_test_count(invalid), 0)


class RegistrationMemoryEvidenceTest(unittest.TestCase):
    log = "  1/1 Test #1: registry_test ........ Passed    0.01 sec"
    receipt = ("1: registration_check B05.cp_to_tt.v1 op=convert.tt domain=4 inputs=4 "
               "guards=7 faults=3 work=10 live_extra=128 format=function.tt@1 guarantee=0 ownership=4")

    def setUp(self):
        def error(message):
            raise ValueError(message)

        self.parser = Mock()
        self.parser.error.side_effect = error
        self.registry = {
            "B05.cp_to_tt.v1": dict(specialist="S18", operation="convert.tt", inputs="function.cp@1",
                                   output="function.tt@1", guarantee="exact", status="available", reason=None),
            "S02.moments.v1": dict(specialist="S02", operation="distribution.moments",
                                   inputs="distribution.markov@1", output="tuple@1", guarantee="enclosed",
                                   status="unavailable", reason="fp-environment"),
        }

    def test_matrix_records_memory_coverage_by_declared_owner(self):
        rows = [replay.ROW.fullmatch(self.receipt)]
        names = {"1": "registry_test"}
        summary = replay.check_memory_evidence(rows, self.registry, names, self.log, self.parser)
        with TemporaryDirectory() as directory:
            path = Path(directory) / "matrix.json"
            replay.write_matrix(path, self.registry, names, rows, [], summary)
            matrix = json.loads(path.read_text())
        specialists = matrix["specialist_memory_coverage"]
        self.assertEqual(set(specialists), {f"S{i:02}" for i in range(1, 101)})
        self.assertEqual(specialists["S18"]["verified"], ["B05.cp_to_tt.v1"])
        self.assertEqual(specialists["S02"]["unavailable"], ["S02.moments.v1"])
        bridge = matrix["registrations"]["B05.cp_to_tt.v1"]
        self.assertEqual(bridge["replays"][0]["ownership_checks"], 4)
        self.assertEqual(bridge["memory_contract"], dict(fixtures=1, guards=7, allocation_faults=3,
                                                         work_cap_pairs=1, live_cap_pairs=1, ownership_checks=4))
        self.assertEqual(matrix["registrations"]["S02.moments.v1"]["memory_contract"]["fixtures"], 0)

    def test_reject_missing_or_unverified_ownership(self):
        self.assertIsNone(replay.ROW.fullmatch(self.receipt.rsplit(" ", 1)[0]))
        row = replay.ROW.fullmatch(self.receipt.replace("ownership=4", "ownership=3"))
        with self.assertRaisesRegex(ValueError, "ownership checks, expected 4"):
            replay.check_memory_evidence([row], self.registry, {"1": "registry_test"}, self.log, self.parser)
        row = replay.ROW.fullmatch(self.receipt)
        with self.assertRaisesRegex(ValueError, "lacks ASan and UBSan evidence"):
            replay.check_memory_evidence([row], self.registry, {"1": "registry_test"}, self.log,
                                         self.parser, require_sanitizers=True)
        with self.assertRaisesRegex(ValueError, "no matching passing CTest run"):
            replay.check_memory_evidence([row], self.registry, {"1": "another_test"}, self.log, self.parser)
        with self.assertRaisesRegex(ValueError, "unexpected memory replay coverage"):
            replay.check_memory_evidence([], self.registry, {}, self.log, self.parser)

    def test_memory_coverage_reports_keep_profile_evidence(self):
        names = {"1": "registry_test"}
        row = replay.ROW.fullmatch(self.receipt + " instrumentation=asan-ubsan")
        imported = replay.IMPORT_ROW.fullmatch(
            "1: import_check function.cp@1 format=function.cp@1 domain=4 size=16 "
            "guards=3 faults=2 work=12 live_extra=32")
        exported = replay.EXPORT_ROW.fullmatch(
            "1: export_check function.cp@1 target=array/row-major-i64 domain=4 bytes=0 guards=3 faults=2 edge=0")
        imports, exports = replay.check_transfer_evidence([imported], [exported], names, self.log, self.parser)
        with self.assertRaisesRegex(ValueError, "export replay has no matching passing CTest run"):
            replay.check_transfer_evidence([], [exported], {}, self.log, self.parser)
        with TemporaryDirectory() as directory:
            directory = Path(directory)
            for rows, state in (([row], "exercised"),
                                ([replay.ROW.fullmatch(self.receipt)], "unverified"),
                                ([row, replay.ROW.fullmatch(self.receipt)], "partial")):
                summary = replay.check_memory_evidence(rows, self.registry, names, self.log, self.parser)
                matrix = replay.write_matrix(directory / "matrix.json", self.registry, names, rows, [], summary)
                replay.write_memory_coverage(directory, matrix, rows, imports, exports, 1, names)
                report = json.loads((directory / "memory-coverage.json").read_text(encoding="utf-8"))
                self.assertEqual(report["registrations"]["B05.cp_to_tt.v1"]["sanitizers"]["state"], state)
                counts = report["registrations"]["B05.cp_to_tt.v1"]["sanitizers"]["asan_ubsan_by_ctest"]
                self.assertEqual(counts, {} if state == "unverified" else {"registry_test": 1})
                self.assertNotIn("sanitizers", matrix["registrations"]["B05.cp_to_tt.v1"])
            text = (directory / "memory-coverage.md").read_text(encoding="utf-8")
        self.assertEqual(len(report["specialists"]), 100)
        self.assertEqual(report["registrations"]["S02.moments.v1"]["state"], "unavailable")
        self.assertEqual(report["imports"]["function.cp@1"]["fixtures"][0]["ctest"], "registry_test")
        self.assertEqual(report["exports"]["array/row-major-i64"]["function.cp@1"][0]["output_cap_pairs"], 0)
        self.assertIn("S02.moments.v1", text)
        self.assertIn("ASan + UBSan", text)


class PublishedInventoryTest(unittest.TestCase):
    def test_specialists_have_independent_contracts(self):
        entries = catalogue_entries()
        ids = [row["id"] for row in entries]
        self.assertEqual(ids, [f"S{i:02}" for i in range(1, 101)])
        self.assertEqual(len({row["fixture"] for row in entries}), len(ids))
        programs, labels = selection.inventory()
        for row in entries:
            test = Path(row["test"]).stem
            self.assertEqual(programs[test] + ".c", row["test"])
            self.assertIn(row["id"], labels[test])

    def test_missing_native_evidence_is_rejected(self):
        pin = "S97.contraction.enclose.v1"
        registry = {pin: {"specialist": "S97"}}
        names = {"1": "registry_examples", "2": "contraction_test"}
        row = {"test": "1", "pin": pin, "inputs": "4,4", "domain": "4",
               "case": "reference-s97", "checks": "1"}
        # The example cannot stand in for a native check of the same signature.
        with self.assertRaisesRegex(ValueError, "without native mathematical"):
            selection.check_evidence(registry, names, [row], [row], "")
        with self.assertRaisesRegex(ValueError, "must be selected"):
            selection.check_evidence(registry, {"2": "context_test"}, [dict(row, test="2")], [], "")


class InventoryTest(unittest.TestCase):
    def setUp(self):
        template = catalogue_entries()[0]
        self.entries = [dict(template, id=f'S{i:02d}', slug=f'case-{i}',
                             kernel=f'area/s{i:02d}_case.c') for i in range(1, 101)]
        self.cases = {}
        for entry in self.entries:
            ident = entry['id']
            selector = PRIMARY_INPUTS.get(ident, 'test.input@1')
            selectors = reference_inputs(ident) if ident in CAPABILITIES else (selector,)
            self.cases[ident] = {'pin': f'{ident}.test.v1', 'operation': 'test.observe',
                                 'operands': [('model', 'TestInput', s) for s in selectors]}
            if WAVE_BY_ID[ident] != 'B0':
                role, provided, requires = CAPABILITIES.get(ident, ('K', f'{ident.lower()}@1', ()))
                entry.update(wave=WAVE_BY_ID[ident], role=role, capabilities=[provided],
                             dependencies=list(requires), inputs=list(dict.fromkeys(selectors)),
                             guarantee='exact', operations=[dict(request='test.observe', contract='observe')])

    def test_three_digits(self):
        validate(self.entries, 'B10')
        files = generated_files(self.entries, self.cases)
        self.assertEqual(len(files), 3)
        for text in files.values():
            self.assertEqual(text.count('"S10"'), 1)
            self.assertEqual(text.count('"S100"'), 1)
            self.assertLess(text.index('"S99"'), text.index('"S100"'))

    def test_bad_inventory(self):
        for change in (dict(id='S10'), dict(id='S101'), dict(slug='case-10'),
                       dict(kernel='area/s10_case.c'), dict(test='../outside_test.c'),
                       dict(variant=-1), dict(variant=65536), dict(variant=True),
                       dict(sweep=dict(scale="n", sizes=[1, 1], limits=["work"])),
                       dict(sweep=dict(scale="n", sizes=[1, 2], limits=["unknown"]))):
            with self.subTest(change=change), self.assertRaises(ValueError):
                validate(self.entries[:-1] + [dict(self.entries[-1], **change)], 'B10')
        del self.cases['S100']
        with self.assertRaises(ValueError):
            generated_files(self.entries, self.cases)

    def test_stable_comparisons(self):
        # New keys on either side of the median must leave every path
        # to an older operation unchanged, including successful charges.
        age = dict(a=3, b=2, c=3, d=2, e=4, f=2, g=3, h=2, i=4)

        def paths(names, path=()):
            if not names:
                return {}
            index = stable_pivot(names, age)
            key = names[index]
            branch = path + (key,)
            return {key: branch, **paths(names[:index], branch), **paths(names[index + 1:], branch)}

        old = paths('bdfh')
        self.assertEqual(old['b'], ('f', 'd', 'b'))
        for expanded in ('abcdfgh', 'abcdefghi'):
            new = paths(expanded)
            self.assertEqual(old, {key: new[key] for key in old})
            old = new

    def test_wave_membership(self):
        for n in range(11):
            wave = f'B{n}'
            ids = required_ids(wave)
            self.assertEqual(len(set(ids)), 50 + 5 * n)
            validate([entry for entry in self.entries if entry['id'] in ids], wave)
        self.assertEqual(required_ids('B3')[-5:], ['S61', 'S62', 'S63', 'S65', 'S91'])
        self.assertEqual(required_ids('B10'), [entry['id'] for entry in self.entries])
        for entries, wave in [(self.entries[:50], 'B1'), (self.entries[:56], 'B1'),
                              (self.entries[:65], 'B3'), (self.entries[1:56], 'B1'),
                              (self.entries[:53] + self.entries[54:55] + self.entries[53:54], 'B1')]:
            with self.subTest(wave=wave), self.assertRaises(ValueError):
                validate(entries, wave)

    def test_inference_contracts(self):
        for change in (dict(role='K'), dict(wave='B3'), dict(guarantee='enclosed'),
                       dict(inputs=['inference.input@2']), dict(capabilities=['inference.messages@2']),
                       dict(capabilities=['inference.tree@1']), dict(dependencies=[]),
                       dict(dependencies=['inference.tree']), dict(dependencies=['inference.tree@2']),
                       dict(operations=[]), dict(operations=self.entries[51]['operations'] * 2)):
            with self.subTest(change=change), self.assertRaises(ValueError):
                validate(self.entries[:51] + [dict(self.entries[51], **change)] + self.entries[52:55], 'B1')
        self.entries[50]['dependencies'] = ['inference.messages@1']
        with self.assertRaisesRegex(ValueError, 'Cyclic'):
            validate(self.entries[:55], 'B1')

    def test_compiled_dependencies(self):
        for index in (56, 58):
            entries = self.entries[:60]
            entries[index] = dict(entries[index], dependencies=[])
            with self.subTest(index=index), self.assertRaises(ValueError):
                validate(entries, 'B2')

    def test_moment_contracts(self):
        entries = [e for e in self.entries if e['id'] in required_ids('B3')]
        for change in (dict(role='K'), dict(dependencies=[]), dict(inputs=['population@1'])):
            with self.subTest(change=change), self.assertRaises(ValueError):
                validate(entries[:-1] + [dict(entries[-1], **change)], 'B3')

    def test_wave_dependency_order(self):
        # S91 ships before S64. Numeric ordering does not imply availability.
        entries = [entry for entry in self.entries if entry['id'] in required_ids('B4')]
        self.assertEqual(self.entries[63]['dependencies'], ['linear.bareiss@1'])
        validate(entries, 'B4')
        self.entries[90]['dependencies'] = ['linear.blocks@1']
        with self.assertRaisesRegex(ValueError, 'later wave'):
            validate(entries, 'B4')

    def test_reference_ownership(self):
        for pin in ('S51.test.v1', 'S52.test.v2', 'S52.test'):
            with self.subTest(pin=pin), self.assertRaises(ValueError):
                self.cases['S52']['pin'] = pin
                generated_files(self.entries, self.cases)

    def test_compiled_inference(self):
        entries = self.entries[50:55]
        cases = {e['id']: self.cases[e['id']] for e in entries}
        dump = ''.join(f'@@ {i}\n{i} {i}.test.v1 test.observe {PRIMARY_INPUTS[i]} -> '
                       'tuple@1 exact status=available contract="observe"\n'
                       for i in cases) + '@@ core\n'
        parser = Mock()
        parser.error.side_effect = ValueError
        path = Mock()
        with patch.object(replay, 'catalogue_entries', return_value=entries), \
                patch.object(replay, 'REFERENCE_CASES', cases):
            path.read_text.return_value = dump
            self.assertEqual(len(replay.read_registry(path, parser)), 5)
            for old, new in [('S51.test.v1', 'S52.test.v1'), ('S51.test.v1', 'S51.test.v2'),
                             ('exact', 'enclosed'), ('inference.input@1', 'inference.input@2')]:
                path.read_text.return_value = dump.replace(old, new, 1)
                with self.subTest(new=new), self.assertRaises(ValueError):
                    replay.read_registry(path, parser)


if __name__ == '__main__':
    unittest.main()
