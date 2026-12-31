"""Build and test a clean source distribution locally. Never publish it."""
import argparse
from datetime import datetime, timezone
from hashlib import sha256
from io import BytesIO
import gzip
import json
import os
from pathlib import Path
import platform
import re
import shlex
import shutil
import stat
import subprocess
import sys
import tarfile
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

if sys.version_info < (3, 10):
    raise SystemExit("Mesh development tools require Python 3.10 or later.")

from mesh_registration_checks import passing_test_count
from mesh_version import check_metadata, parse_version, read_version
from release_benchmarks import summary

ROOT = Path(__file__).resolve().parents[1]
# Include only the distribution's inputs. Git history, papers, local runs,
# caches and CI credentials are never needed to consume the library.
PATTERNS = (
    '.clang-format', '.gitattributes', '.gitignore', 'README.md', 'LICENSE', 'Makefile', 'RELEASE_NOTES.md', 'VERSION',
    'SECURITY.md', 'CONTRIBUTING.md', 'CHANGELOG.md', 'SUPPORT.md', 'CITATION.cff',
    'AUTHORS.md', 'CONTRIBUTORS.md', 'CODE_OF_CONDUCT.md', 'GOVERNANCE.md', 'MAINTAINERS.md',
    'packaging/conan/conanfile.py', 'packaging/vcpkg/ports/mesh/vcpkg.json',
    'packaging/vcpkg/ports/mesh/portfile.cmake',
    'CMakeLists.txt', 'cmake/*.cmake', 'cmake/*.in', 'cmake/*.sources',
    'include/**/*.h', 'src/**/*.c', 'docs/**/*.md', 'examples/*/*.c',
    'examples/common/example.h', 'examples/integration/vector_adapter.h',
    'examples/catalogue.tsv', 'examples/README.md', 'examples/CMakeLists.txt', 'examples/Makefile',
    'tests/README.md', 'tests/fuzz/README.md', 'tests/*/*.h', 'tests/*/*.c', 'tests/*/*.cpp', 'tests/*/*.inc', 'tests/*/*.def',
    'tests/*/*.py', 'tests/*/*.tsv', 'tests/compatibility/*.json', 'tests/*/*/*.inc', 'benchmarks/README.md', 'benchmarks/results-linux-x86_64.txt',
    'benchmarks/*.def', 'benchmarks/*.c', 'benchmarks/*.py', 'benchmarks/*/*.inc',
    'benchmarks/*/*.c', 'benchmarks/*/*.h', 'benchmarks/*/*.py', 'benchmarks/*/*.md',
    'benchmarks/*/*.json', 'benchmarks/*/*.tsv', 'benchmarks/*/*.cmake', 'benchmarks/*/*.mk', 'benchmarks/*/*.list',
    'tools/*.py', 'tools/*.json', 'tools/*.c', 'tools/manual/*.css', 'tools/manual/*.js',
    'tools/manual/requirements.txt',
)

SHARED_OPTIONS = {
    'BUILD_SHARED_LIBS': 'ON',
    'CMAKE_BUILD_TYPE': 'Release',
    'MESH_WARNINGS_AS_ERRORS': 'ON',
    'MESH_CHECK_REGISTRATIONS': 'ON',
    'MESH_BUILD_BENCHMARKS': 'ON',
}
STATIC_MAKE = ('make', '-j1', 'BUILD_DIR=build/static')


def checksum(path):
    digest = sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(block)
    return digest.hexdigest()


def archive(directory, root, name, files):
    path = directory / (name + '.zip')
    entries = sorted(set(files))
    with ZipFile(path, 'w') as package:
        for file in entries:
            if file.is_symlink() or file.resolve() != file.absolute():
                raise ValueError(f'Unexpected link in distribution: {file}')
            info = ZipInfo(name + '/' + file.relative_to(root).as_posix())
            info.create_system = 3
            info.external_attr = 0o100644 << 16
            package.writestr(info, file.read_bytes(), compress_type=ZIP_DEFLATED)
    with ZipFile(path) as package:
        for file in entries:
            if package.read(name + '/' + file.relative_to(root).as_posix()) != file.read_bytes():
                raise ValueError(f'Archive mismatch: {file}')
    digest = checksum(path)
    (directory / (path.name + '.sha256')).write_text(f'{digest}  {path.name}\n', encoding='ascii')
    print(f'{name}: {len(entries)} files, SHA-256 {digest}', flush=True)
    return path


def source_tarball(package):
    """Use the already verified ZIP as the single source of names and contents."""
    path = package.with_suffix('.tar.gz')
    with ZipFile(package) as source, path.open('wb') as output:
        # Exclude local timestamps, owners and paths from the public archive.
        with gzip.GzipFile(filename='', fileobj=output, mode='wb', mtime=0) as compressed:
            with tarfile.open(mode='w|', fileobj=compressed) as target:
                for entry in source.infolist():
                    info = tarfile.TarInfo(entry.filename)
                    info.size = entry.file_size
                    with source.open(entry) as stream:
                        target.addfile(info, stream)
    with ZipFile(package) as source, tarfile.open(path, 'r:gz') as target:
        if target.getnames() != source.namelist():
            raise ValueError('Source archive inventories disagree')
        for entry in target:
            if not entry.isfile() or target.extractfile(entry).read() != source.read(entry.name):
                raise ValueError(f'Tarball mismatch: {entry.name}')
    path.with_name(path.name + '.sha256').write_text(f'{checksum(path)}  {path.name}\n', encoding='ascii')
    return path


def checkout_git(root):
    """Bind release commands to the intended repository root."""
    # Hooks and parent build systems may export a different checkout or
    # staging area. Read both HEAD and the index from the requested root.
    env = {key: value for key, value in os.environ.items() if not key.startswith('GIT_')}
    env['GIT_NO_REPLACE_OBJECTS'] = '1'

    def git(*args):
        return subprocess.check_output(['git', *args], cwd=root, env=env)

    if git('rev-parse', '--show-prefix').strip():
        raise ValueError('Run release verification from a Mesh repository')
    return git


def clean_revision(git):
    commit = git('rev-parse', '--verify', 'HEAD^{commit}').decode('ascii').strip()
    if git('diff', '--cached', '--name-only', '-z', commit, '--') or git('diff', '--name-only', '-z', '--'):
        raise ValueError('Commit tracked changes before preparing a release')
    return commit


def source_package(root, work):
    """Pin a commit before selecting files. Never glob the live checkout."""
    git = checkout_git(root)
    commit = clean_revision(git)
    print('Source commit', commit, flush=True)
    snapshot = work / 'snapshot'
    with ZipFile(BytesIO(git('archive', '--format=zip', commit))) as tree:
        for info in tree.infolist():
            if stat.S_ISLNK(info.external_attr >> 16):
                raise ValueError(f'Unexpected link in source tree: {info.filename}')
        tree.extractall(snapshot)
    version = read_version(snapshot)
    package = archive(work, snapshot, f'Mesh-{version}-source',
                      (p for pattern in PATTERNS for p in snapshot.glob(pattern)))
    return commit, package


def verify(source, work, full, commit, failure_prefix, log_directory):
    def run(*command, output=None, env=None):
        print('+', *command, flush=True)
        if output:
            with output.open('wb') as log:
                result = subprocess.run(command, cwd=source, env=env, stdout=log, stderr=subprocess.STDOUT)
            if result.returncode:
                failure = log_directory / f'failed-{failure_prefix}-{output.name}'
                output.replace(failure)
                print('Full failure log:', failure, file=sys.stderr)
                result.check_returncode()
        else:
            subprocess.run(command, check=True, cwd=source, env=env)

    py = sys.executable
    run(py, 'tools/check_layout.py')
    run(py, 'tools/check_abi.py', '--cc', 'cc', '--cxx', 'c++')
    run(*STATIC_MAKE, 'test', 'docs-check')
    # Compile the literal public quickstart so drift in the README fails the candidate.
    readme = (source / 'README.md').read_text(encoding='utf-8')
    snippet, = re.findall(r'^```c\n(.*?)^```$', readme, re.MULTILINE | re.DOTALL)
    (work / 'dot.c').write_text(snippet, encoding='utf-8')
    run('cc', '-std=c11', '-Iinclude', work / 'dot.c', 'build/static/lib/libmesh.a', '-lm', '-o', work / 'dot')
    if subprocess.check_output([work / 'dot'], cwd=source, text=True).strip() != 'dot = 21':
        raise ValueError('README calculation disagrees with the documented result')
    # Exercise the standalone Makefile against only the delivered static package.
    prefix = work / 'make-prefix'
    run(*STATIC_MAKE, f'PREFIX={prefix}', 'install')
    if shutil.which('pkg-config'):
        from check_package import check_pkg_config
        shutil.copyfile(work / 'dot.c', work / 'main.c')
        check_pkg_config(prefix, work)
    run('make', '-j1', '-C', prefix / 'share/doc/Mesh/examples', f'PREFIX={prefix}', 'check')
    run('cc', '-std=c11', '-Iinclude', '-c', 'tests/integration/public_layout.c', '-o', work / 'layout.o')
    run('c++', '-std=c++17', '-O2', '-Iinclude', 'tests/integration/headers_test.cpp',
        work / 'layout.o', 'build/static/lib/libmesh.a', '-lm', '-o', work / 'static_headers')
    run(work / 'static_headers')
    build = work / 'shared'
    run('cmake', '-G', 'Unix Makefiles', '-S', '.', '-B', build, f'-DPython3_EXECUTABLE={py}',
        *(f'-D{name}={value}' for name, value in SHARED_OPTIONS.items()))
    run('cmake', '--build', build, '-j1')
    run('cmake', '--build', build, '--target', 'mesh_registry_dump', '-j1')
    if full and sys.platform.startswith('linux'):
        # Only the checkout has the immutable tag. Test the binary from the
        # extracted candidate, using the consumer source in this clean checkout.
        run(py, ROOT / 'tools/check_consumer.py', '--current-build-dir', build,
            output=work / 'consumer-rc1.txt')
    run(build / 'mesh_registry_dump', output=work / 'registry.txt')
    run('ctest', '--test-dir', build, '-j1', '--no-tests=error', '-V', output=work / 'replay.txt')
    run(py, 'tools/mesh_registration_checks.py', work / 'registry.txt', work / 'replay.txt',
        '--require-oracles', '--require-inputs', '--matrix', work / 'matrix.json')
    run(py, 'tools/mesh_registry_docs.py', build / 'mesh_registry_dump', '--check')
    # Freeze the reviewed inventory explicitly. Editing both an inventory
    # and its generator must not silently shrink a release candidate.
    registrations = read_json(work / 'matrix.json')['registrations']
    families = {row['specialist'] for row in registrations.values()} - {'core'}
    if len(registrations) != 394 or families != {f'S{i:02}' for i in range(1, 101)}:
        raise ValueError('Candidate requires 394 registrations spanning all 100 specialist families')
    if any(not row['replays'] or not row['oracle_receipts'] for row in registrations.values()):
        raise ValueError('Incomplete release replay or mathematical evidence')
    # The extracted distribution is below the original checkout. Prevent
    # Git discovery from attributing its parent’s working state to this build.
    benchmark_env = {name: value for name, value in os.environ.items()
                     if not name.startswith(('MESH_BENCH_', 'GIT_'))}
    benchmark_env['GIT_CEILING_DIRECTORIES'] = str(source.parent.resolve())
    benchmark_env.update(MESH_BENCH_REVISION=commit, MESH_BENCH_DIRTY='0',
                         MESH_BENCH_BUILD='CMake Release shared')
    run(py, 'benchmarks/run.py', '--binary', build / 'mesh_benchmark', '--full' if full else '--quick',
        '--json', work / 'benchmark.json', env=benchmark_env)
    run(py, 'benchmarks/inventory/catalogue.py', '--registry', work / 'registry.txt',
        '--matrix', work / 'matrix.json', '--report', work / 'benchmark.json')
    (work / 'measurements.md').write_text(summary(read_json(work / 'benchmark.json'), commit),
                                          encoding='utf-8')
    if full:
        run('cmake', '--build', build, '--target', 'mesh_pin_checks', '-j1')
        run(py, 'benchmarks/run.py', '--binary', build / 'mesh_benchmark', '--registrations',
            '--json', work / 'registrations.json', env=benchmark_env)
        run(py, 'benchmarks/inventory/catalogue.py', '--registry', work / 'registry.txt',
            '--matrix', work / 'matrix.json', '--registration-report', work / 'registrations.json')
    run(py, 'tools/build_manual.py', '--output', work / 'html')


def read_json(path):
    return json.loads(path.read_text(encoding='utf-8'))


def version_details(source):
    version = read_version(source)
    numeric, _ = parse_version(version)
    header = (source / 'include/mesh/mesh.h').read_text(encoding='utf-8')
    library = re.search(r'^#define MESH_VERSION_STRING "([^"]+)"$', header, re.MULTILINE)[1]
    abi = int(re.search(r'^#define MESH_API_VERSION (\d+)u$', header, re.MULTILINE)[1])
    work_v2 = re.search(r'^#define MESH_WORK_MODEL_V2 "([^"]+)"$', header, re.MULTILINE)[1]
    if numeric != library:
        raise ValueError(f'Release {version} does not match library version {library}')
    return {'candidate': version, 'library': library, 'c_api': abi, 'work_models': ['mesh.work.v1', work_v2]}


def build_details(source, build):
    def tool_version(*command):
        return subprocess.check_output([*command, '--version'], cwd=source, text=True).splitlines()[0]

    make_query = (
        'mesh-release-config: ; '
        '@$(foreach name,CC AR CPPFLAGS CFLAGS FPFLAGS LDFLAGS LDLIBS,$(info $(name)=$($(name)))):'
    )
    make_settings = subprocess.check_output(
        [*STATIC_MAKE, '--no-print-directory', f'--eval={make_query}', 'mesh-release-config'],
        cwd=source, text=True,
    )
    static = dict(line.split('=', 1) for line in make_settings.splitlines())
    cache = {}
    for line in (build / 'CMakeCache.txt').read_text(encoding='utf-8').splitlines():
        match = re.fullmatch(r'([\w]+):\w+=(.*)', line)
        if match:
            cache[match[1]] = match[2]
    shared = {name: cache[name] for name in (
        *SHARED_OPTIONS, 'CMAKE_GENERATOR', 'BUILD_TESTING', 'MESH_BUILD_EXAMPLES',
        'MESH_SANITIZE', 'MESH_COVERAGE', 'CMAKE_C_FLAGS', 'CMAKE_C_FLAGS_RELEASE',
        'CMAKE_CXX_FLAGS', 'CMAKE_CXX_FLAGS_RELEASE',
    )}
    for language in ('C', 'CXX'):
        compiler_file, = (build / 'CMakeFiles').glob(f'*/CMake{language}Compiler.cmake')
        definitions = compiler_file.read_text(encoding='utf-8')
        shared[f'{language.lower()}_compiler'] = {
            'executable': Path(cache[f'CMAKE_{language}_COMPILER']).name,
            'id': re.search(rf'^set\(CMAKE_{language}_COMPILER_ID "([^"]+)"\)$', definitions, re.MULTILINE)[1],
            'version': re.search(rf'^set\(CMAKE_{language}_COMPILER_VERSION "([^"]+)"\)$', definitions, re.MULTILINE)[1],
        }
    cmake_version = '.'.join(cache[f'CMAKE_CACHE_{part}_VERSION'] for part in ('MAJOR', 'MINOR', 'PATCH'))
    return {
        'static_make': {'make': tool_version('make'), 'settings': static,
                        'c_compiler': tool_version(*shlex.split(static['CC']))},
        'static_headers': {'c_compiler': tool_version('cc'), 'cxx_compiler': tool_version('c++'),
                           'c_standard': 'C11', 'cxx_standard': 'C++17'},
        'shared_cmake': {'cmake_version': cmake_version, **shared},
    }


def evidence_counts(source, work, full):
    registrations = read_json(work / 'matrix.json')['registrations']
    replays = [item for pin in registrations.values() for item in pin['replays']]
    receipts = [item for pin in registrations.values() for item in pin['oracle_receipts']]
    ctest = (work / 'replay.txt').read_text(encoding='utf-8')
    test_total = passing_test_count(ctest)
    if not test_total:
        raise ValueError('Missing successful CTest summary')
    benchmark = read_json(work / 'benchmark.json')
    groups = benchmark['specialists'].values()
    cases = [case for group in groups for case in group['cases']]
    examples = (source / 'examples/catalogue.tsv').read_text(encoding='utf-8').splitlines()
    counts = {
        'specialists': len(read_json(source / 'tools/specialists.json')),
        'examples': sum(bool(line.strip()) and not line.lstrip().startswith('#') for line in examples),
        'ctest_tests_passed': test_total,
        'public_headers': len(list((source / 'include/mesh').rglob('*.h'))),
        'public_symbols': (source / 'tests/integration/public_symbols.inc').read_text(
            encoding='utf-8').count('linked(&'),
        'operations': len({pin['operation'] for pin in registrations.values()}),
        'registrations': len(registrations),
        'available_registrations': sum(pin['status'] == 'available' for pin in registrations.values()),
        'replayed_registrations': sum(bool(pin['replays']) for pin in registrations.values()),
        'replay_fixtures': len(replays),
        'oracle_receipts': len(receipts),
        'oracle_checks': sum(item['checks'] for item in receipts),
        'family_benchmarks': {
            'mode': benchmark['mode'],
            'work_model': benchmark['work_model'],
            'specialists': len(benchmark['specialists']),
            'cases': len(cases),
            'distinct_case_seeds': len({case['seed'] for case in cases}),
            'boundary_cases': sum(len(group['boundaries']) for group in groups),
            'samples_per_measurement': benchmark['samples'],
        },
    }
    if full:
        report = read_json(work / 'registrations.json')
        sources = [data for pin in report['registrations'].values() for data in pin['sources'].values()]
        counts['registration_benchmarks'] = {
            'registrations': len(report['registrations']),
            'work_model': report['work_model'],
            'timing_profile': report['timing_profile'],
            'observations': sum(len(data['observations']) for data in sources),
            'reference_cases': sum(len(data['references']) for data in sources),
        }
    return counts


def publish_bundle(source, work, dest, release_name, commit, versions, package, manual, full):
    tarball = source_tarball(package)
    downloads = (package, tarball, manual)
    sums = work / 'SHA256SUMS'
    sums.write_text(''.join(f'{checksum(path)}  {path.name}\n' for path in downloads), encoding='ascii')
    artifacts = [*downloads, sums, *(work / (path.name + '.sha256') for path in downloads),
                 *(work / name for name in ('registry.txt', 'replay.txt', 'matrix.json', 'benchmark.json', 'measurements.md'))]
    if full:
        artifacts.append(work / 'registrations.json')
        if sys.platform.startswith('linux'):
            artifacts.append(work / 'consumer-rc1.txt')
    evidence = {path.name: {'sha256': checksum(path), 'bytes': path.stat().st_size} for path in artifacts}
    for path in (package, manual):
        with ZipFile(path) as zip_file:
            evidence[path.name]['files'] = len(zip_file.infolist())
    evidence[tarball.name]['files'] = evidence[package.name]['files']
    manifest = {
        'schema_version': 1,
        'release': release_name,
        'distribution': parse_version(versions['candidate'])[1],
        'versions': versions,
        'source': {'commit': commit, 'tracked_tree_clean': True, 'scope': 'committed distribution allowlist'},
        'created_utc': datetime.now(timezone.utc).isoformat(),
        'platform': {'system': platform.system(), 'release': platform.release(), 'machine': platform.machine(),
                     'description': platform.platform(), 'python': platform.python_version()},
        'build': build_details(source, work / 'shared'),
        'verification': {
            'status': 'passed',
            'profile': 'full' if full else 'quick',
            'checks': {
                'source_snapshot': 'passed',
                'layout_and_abi': 'passed',
                'readme_calculation': 'passed',
                'static_make_and_installed_examples': 'passed',
                'static_c_and_cxx_headers': 'passed',
                'rc1_linked_consumer': 'passed' if full and sys.platform.startswith('linux') else 'skipped',
                'shared_ctest_and_installed_consumer': 'passed',
                'registry_and_oracle_replay': 'passed',
                'family_benchmarks': 'passed',
                'registration_pin_checks': 'passed' if full else 'skipped',
                'registration_benchmarks': 'passed' if full else 'skipped',
                'manual': 'passed',
            },
            'counts': evidence_counts(source, work, full),
            'limitations': [
                'Verification covers the recorded host and toolchain.',
                'Sanitizer and coverage profiles are outside this verifier.',
                'Benchmark measurements describe the tested cases and local run conditions.',
                'Registration replay and oracle receipts cover the signatures recorded in the matrix.',
            ],
        },
        'artifacts': evidence,
    }
    staging = work / 'bundle'
    staging.mkdir()
    (staging / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    for path in artifacts:
        path.rename(staging / path.name)
    return staging.rename(dest / release_name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--full', action='store_true', help='run all benchmark seeds')
    args = parser.parse_args()
    build = ROOT / 'build'
    build.mkdir(exist_ok=True)
    # Verify the extracted archive and stage a complete bundle before publishing it.
    with tempfile.TemporaryDirectory(prefix='.verify-', dir=build) as temp:
        work = Path(temp)
        commit, package = source_package(ROOT, work)
        run_id = work.name.removeprefix('.verify-')
        with ZipFile(package) as source_zip:
            source_zip.extractall(work)
        source = work / package.stem
        versions = version_details(source)
        version = versions['candidate']
        distribution = parse_version(version)[1]
        dest = build / ('prerelease' if distribution == 'prerelease' else 'release')
        dest.mkdir(exist_ok=True)
        release_name = f'Mesh-{version}-{commit[:12]}-{run_id}'
        check_metadata(source)
        verify(source, work, args.full, commit, release_name, dest)
        html = work / 'html'
        manual = archive(work, html, f'Mesh-{version}-manual', (p for p in html.rglob('*') if p.is_file()))
        bundle = publish_bundle(source, work, dest, release_name, commit, versions, package, manual, args.full)
    print('Verified release in', bundle)


if __name__ == '__main__':
    main()
