"""Check package provenance in a disposable repository, even from a source ZIP."""
from hashlib import sha256
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import patch
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools'))
import stage_release
import verify_release
import release_benchmarks


class MeasurementTest(unittest.TestCase):
    def test_reference_scope_and_clock_floor_survive_seed_selection(self):
        contract = {'output': 'Mean.', 'case': 'mean', 'references': [
            {'name': name, 'method': 'Average.', 'assumption': 'No bounds.', 'scope': 'weaker_result'}
            for name in ('a', 'b')
        ]}
        case = {'seed': 1, 'size': 8, 'case': 'mean', 'references': ['a', 'b'],
                'work_cap': 10, 'byte_cap': 100, 'timing': 'checked_trial',
                'routed': 'ok', 'routed_us': {'median': 1}, 'routed_peak': 80,
                'a': 'ok', 'a_us': {'median': 0.01}, 'b': 'budget'}
        metrics = [{'id': 'S100', 'row': 1, 'name': method, 'near_clock_floor': method == 'a_us'}
                   for method in ('a_us', 'routed_us')]
        report = {'mode': 'full', 'work_model': 'mesh.work.v1', 'samples': 7,
                  'instrumentation': {'metrics': metrics}, 'contracts': {'S100': [contract]},
                  'specialists': {'S100': {'name': 'means', 'cases': [{'seed': 2}, case]}}}
        with patch.object(release_benchmarks, 'SERIES', {'S100': 'size'}):
            output = release_benchmarks.summary(report, 'abc')
        self.assertIn('weaker result', output)
        self.assertIn('| 1.000 | 80 | 0.010 † | budget |', output)



@unittest.skipUnless(shutil.which('git'), 'Release packaging requires Git')
class SnapshotTest(unittest.TestCase):
    def setUp(self):
        # A parent Git hook may export its own repository and index paths.
        environment = patch.dict(os.environ)
        environment.start()
        self.addCleanup(environment.stop)
        for name in list(os.environ):
            if name.startswith("GIT_"):
                del os.environ[name]
        os.environ["GIT_CONFIG_NOSYSTEM"] = "1"
        os.environ["GIT_CONFIG_GLOBAL"] = os.devnull
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        directory = Path(temporary.name).resolve()
        self.root = directory / 'repo'
        self.work = directory / 'packages'
        self.root.mkdir()
        self.work.mkdir()
        self.git('init', '-q')

    def git(self, *args):
        return subprocess.check_output(['git', *args], cwd=self.root)

    def write(self, name, contents):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(contents)

    def commit(self):
        self.git('add', '.')
        self.git('-c', 'user.name=Test', '-c', 'user.email=test@example.invalid',
                 'commit', '--no-gpg-sign', '-qm', 'fixture')
        return self.git('rev-parse', 'HEAD').decode('ascii').strip()

    def test_committed_files_only(self):
        self.write('README.md', b'committed')
        clients = ['Makefile', 'CMakeLists.txt', 'README.md', 'catalogue.tsv',
                   'common/example.h', 'integration/application.c',
                   'integration/vector_adapter.c', 'integration/vector_adapter.h']
        governance = ['SECURITY.md', 'CONTRIBUTING.md', 'CHANGELOG.md', 'SUPPORT.md', 'CITATION.cff',
                      'CODE_OF_CONDUCT.md', 'AUTHORS.md', 'CONTRIBUTORS.md', 'GOVERNANCE.md', 'MAINTAINERS.md',
                      'packaging/conan/conanfile.py',
                      'packaging/vcpkg/ports/mesh/vcpkg.json', 'packaging/vcpkg/ports/mesh/portfile.cmake']
        for name in [*governance, *(f'examples/{name}' for name in clients)]:
            self.write(name, b'distribution input')
        self.write('.gitattributes', b'*.md text eol=lf\n')
        self.write('.github/workflows/ci.yml', b'private workflow')
        commit = self.commit()
        self.write('tools/draft.json', b'private')
        with patch.dict(os.environ, GIT_DIR=str(self.work / 'other'), GIT_INDEX_FILE='other-index'):
            selected, archive = verify_release.source_package(self.root, self.work)
        self.assertEqual(selected, commit)
        with self.assertRaises(ValueError):
            verify_release.checkout_git(self.root / 'examples')
        source = verify_release.SOURCE
        with ZipFile(archive) as package:
            expected = [f'{source}/{name}' for name in ['README.md', '.gitattributes', *governance]]
            expected.extend(f'{source}/examples/{name}' for name in clients)
            self.assertCountEqual(package.namelist(), expected)
            self.assertEqual(package.read(f'{source}/README.md'), b'committed')
        self.write('README.md', b'uncommitted')
        with self.assertRaises(ValueError):
            verify_release.source_package(self.root, self.work)
        self.git('add', 'README.md')
        with self.assertRaises(ValueError):
            verify_release.source_package(self.root, self.work)
        self.write('README.md', b'committed')
        with self.assertRaises(ValueError):
            verify_release.source_package(self.root, self.work)

    def test_public_staging_excludes_logs_and_rejects_mixed_revisions(self):
        commit = '1' * 40
        manifest = {
            'versions': {'candidate': verify_release.VERSION}, 'distribution': 'prerelease',
            'verification': {'profile': 'full', 'status': 'passed'},
            'source': {'commit': commit, 'tracked_tree_clean': True}, 'artifacts': {},
            'build': {'internal': 'sensitive-path'},
        }
        self.write('replay.txt', b'local logs')
        binaries = [self.root / name for name in stage_release.BINARIES]
        for name in [*stage_release.SOURCES, *stage_release.BINARIES]:
            self.write(name, name.encode())
            digest = sha256(name.encode()).hexdigest()
            self.write(name + '.sha256', f'{digest}  {name}\n'.encode())
            if name in stage_release.BINARIES:
                self.write(name + '.commit', commit.encode())
            else:
                manifest['artifacts'][name] = {'sha256': digest}
        self.write('manifest.json', json.dumps(manifest).encode())
        dest = self.work / 'staged'
        with self.assertRaises(ValueError):
            stage_release.stage(self.root, dest, binaries[:-1], commit)
        self.write(binaries[0].name + '.commit', b'wrong')
        with self.assertRaises(ValueError):
            stage_release.stage(self.root, dest, binaries, commit)
        self.write(binaries[0].name + '.commit', commit.encode())
        self.write(binaries[0].name, b'changed')
        with self.assertRaises(ValueError):
            stage_release.stage(self.root, dest, binaries, commit)
        self.assertFalse(dest.exists())
        self.write(binaries[0].name, binaries[0].name.encode())
        stage_release.stage(self.root, dest, binaries, commit)
        self.assertCountEqual([p.name for p in dest.iterdir()],
                              [*stage_release.SOURCES, *stage_release.BINARIES, 'manifest.json', 'SHA256SUMS'])
        self.assertNotIn('sensitive-path', (dest / 'manifest.json').read_text())
        expected = [f'{sha256(p.read_bytes()).hexdigest()}  {p.name}'
                    for p in sorted(dest.iterdir()) if p.name != 'SHA256SUMS']
        self.assertEqual((dest / 'SHA256SUMS').read_text().splitlines(), expected)
        with self.assertRaises(FileExistsError):
            stage_release.stage(self.root, dest, binaries, commit)

    def test_bundles_only_publish_current_verified_evidence(self):
        self.write('include/mesh/mesh.h', b'#define MESH_VERSION_STRING "1.0.0"\n'
                                      b'#define MESH_API_VERSION 1u\n'
                                      b'#define MESH_WORK_MODEL_V2 "mesh.work.v2"\n')
        self.write('tools/specialists.json', b'[{"id":"S01"}]')
        self.write('tests/integration/public_symbols.inc', b'if (!linked(&example)) return false;')
        self.write('examples/catalogue.tsv', b'# header\nexample.c\tS01\n')
        commit = self.commit()

        def verify(source, work, full, source_commit, _):
            self.assertTrue((source / 'include/mesh/mesh.h').is_file())
            self.assertEqual(source_commit, commit)
            (work / 'html').mkdir()
            (work / 'html/index.html').write_text('manual', encoding='utf-8')
            (work / 'registry.txt').write_text('registry', encoding='utf-8')
            (work / 'replay.txt').write_text('100% tests passed, 0 tests failed out of 2\n', encoding='utf-8')
            matrix = {'registrations': {'pin': {'operation': 'sum', 'status': 'available', 'replays': [{}],
                                                 'oracle_receipts': [{'checks': 3}]}}}
            benchmark = {'mode': 'full' if full else 'quick', 'work_model': 'mesh.work.v1', 'samples': 7,
                         'specialists': {'S01': {'cases': [{'seed': 1}], 'boundaries': [{}]}}}
            (work / 'matrix.json').write_text(json.dumps(matrix), encoding='utf-8')
            (work / 'benchmark.json').write_text(json.dumps(benchmark), encoding='utf-8')
            (work / 'measurements.md').write_text('measurements', encoding='utf-8')
            (work / 'unused.json').write_text('{}', encoding='utf-8')
            if full:
                report = {'work_model': 'mesh.work.v1', 'timing_profile': 'quick', 'registrations': {
                    'pin': {'sources': {'grid': {'observations': [{}], 'references': [{}, {}]}}},
                }}
                (work / 'registrations.json').write_text(json.dumps(report), encoding='utf-8')

        with patch.object(verify_release, 'ROOT', self.root), patch.object(verify_release, 'verify', verify), \
                patch.object(verify_release, 'build_details', return_value={'fixture': 'toolchain'}):
            dest = self.root / 'build/prerelease'
            for index, flags in enumerate((['--full'], [], []), 1):
                with patch.object(sys, 'argv', ['verify_release.py', *flags]):
                    verify_release.main()
                bundles = list(dest.iterdir())
                self.assertEqual(len(bundles), index)

            for bundle in bundles:
                self.assertTrue(bundle.name.startswith(f'Mesh-{verify_release.VERSION}-{commit[:12]}-'))
                manifest = json.loads((bundle / 'manifest.json').read_text(encoding='utf-8'))
                self.assertEqual(manifest['release'], bundle.name)
                self.assertEqual(manifest['source']['commit'], commit)
                self.assertEqual(manifest['versions']['candidate'], verify_release.VERSION)
                verification = manifest['verification']
                self.assertEqual(verification['status'], 'passed')
                self.assertEqual(verification['counts']['ctest_tests_passed'], 2)
                self.assertEqual(verification['counts']['oracle_checks'], 3)
                self.assertEqual(verification['counts']['public_symbols'], 1)
                self.assertEqual(verification['counts']['operations'], 1)
                self.assertEqual(verification['counts']['family_benchmarks']['cases'], 1)
                full = verification['profile'] == 'full'
                self.assertEqual((bundle / 'registrations.json').exists(), full)
                self.assertEqual('registration_benchmarks' in verification['counts'], full)
                artifacts = manifest['artifacts']
                self.assertCountEqual((path.name for path in bundle.iterdir()), [*artifacts, 'manifest.json'])
                self.assertEqual(manifest['distribution'], 'prerelease')
                downloads = [f'{verify_release.SOURCE}.zip', f'{verify_release.SOURCE}.tar.gz',
                             f'{verify_release.MANUAL}.zip']
                self.assertEqual((bundle / 'SHA256SUMS').read_text().splitlines(),
                                 [f'{artifacts[name]["sha256"]}  {name}' for name in downloads])
                with ZipFile(bundle / downloads[0]) as source, tarfile.open(bundle / downloads[1]) as tar:
                    self.assertEqual(tar.getnames(), source.namelist())
                    for entry in tar:
                        self.assertEqual(tar.extractfile(entry).read(), source.read(entry.name))
                        self.assertEqual(entry.mtime, 0)
                self.assertIn('measurements.md', artifacts)
                self.assertNotIn('unused.json', artifacts)
                for name, artifact in artifacts.items():
                    payload = (bundle / name).read_bytes()
                    self.assertEqual(sha256(payload).hexdigest(), artifact['sha256'])
                    self.assertEqual(len(payload), artifact['bytes'])
                    if name.endswith(('.zip', '.tar.gz')):
                        self.assertEqual((bundle / (name + '.sha256')).read_text(encoding='ascii'),
                                         f'{artifact["sha256"]}  {name}\n')

            with patch.object(verify_release, 'verify', side_effect=ValueError('verification failed')), \
                    patch.object(sys, 'argv', ['verify_release.py']):
                with self.assertRaisesRegex(ValueError, 'verification failed'):
                    verify_release.main()
            self.assertCountEqual(dest.iterdir(), bundles)


if __name__ == '__main__':
    unittest.main()
