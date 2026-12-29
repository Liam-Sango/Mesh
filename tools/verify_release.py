"""Build and test a clean private source distribution locally. Never publish it."""
import argparse
from hashlib import sha256
from io import BytesIO
import stat
from pathlib import Path
import subprocess
import sys
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

ROOT = Path(__file__).resolve().parents[1]
SOURCE = 'Mesh-private-prerelease'
MANUAL = 'Mesh-manual'
# Include only the distribution's inputs. Git history, papers, local runs,
# caches and CI credentials are never needed to consume the library.
PATTERNS = (
    '.clang-format', '.gitignore', 'README.md', 'LICENSE', 'Makefile', 'RELEASE_NOTES.md',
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
    digest = sha256(path.read_bytes()).hexdigest()
    (directory / (path.name + '.sha256')).write_text(f'{digest}  {path.name}\n', encoding='ascii')
    print(f'{name}: {len(entries)} files, SHA-256 {digest}', flush=True)
    return path


def source_package(root, work):
    """Pin a commit before selecting files. Never glob the live checkout."""
    def git(*args):
        return subprocess.check_output(['git', *args], cwd=root)

    if git('rev-parse', '--show-prefix').strip():
        raise ValueError('Run release verification from a Mesh repository')
    commit = git('rev-parse', '--verify', 'HEAD^{commit}').decode('ascii').strip()
    if git('diff', '--name-only', '-z', commit, '--'):
        raise ValueError('Commit tracked changes before building a private release')
    print('Source commit', commit, flush=True)
    snapshot = work / 'snapshot'
    with ZipFile(BytesIO(git('archive', '--format=zip', commit))) as tree:
        for info in tree.infolist():
            if stat.S_ISLNK(info.external_attr >> 16):
                raise ValueError(f'Unexpected link in source tree: {info.filename}')
        tree.extractall(snapshot)
    return archive(work, snapshot, SOURCE, (p for pattern in PATTERNS for p in snapshot.glob(pattern)))


def verify(source, work, full):
    def run(*command, output=None):
        print('+', *command, flush=True)
        if output:
            with output.open('wb') as log:
                result = subprocess.run(command, cwd=source, stdout=log, stderr=subprocess.STDOUT)
            if result.returncode:
                failure = work.parent / ('failed-' + output.name)
                output.replace(failure)
                print('Full failure log:', failure, file=sys.stderr)
                result.check_returncode()
        else:
            subprocess.run(command, check=True, cwd=source)

    py = sys.executable
    run(py, 'tools/check_layout.py')
    run(py, 'tools/check_abi.py', '--cc', 'cc', '--cxx', 'c++')
    run('make', '-j1', 'BUILD_DIR=build/static', 'test', 'docs-check')
    # Exercise the standalone Makefile against only the delivered static package.
    prefix = work / 'make-prefix'
    run('make', '-j1', 'BUILD_DIR=build/static', f'PREFIX={prefix}', 'install')
    run('make', '-j1', '-C', prefix / 'share/doc/Mesh/examples', f'PREFIX={prefix}', 'check')
    run('c++', '-std=c++17', '-O2', '-Iinclude', 'tests/integration/headers_test.cpp',
        'build/static/lib/libmesh.a', '-lm', '-o', work / 'static_headers')
    run(work / 'static_headers')
    build = work / 'shared'
    run('cmake', '-G', 'Unix Makefiles', '-S', '.', '-B', build, f'-DPython3_EXECUTABLE={py}', '-DBUILD_SHARED_LIBS=ON', '-DCMAKE_BUILD_TYPE=Release',
        '-DMESH_WARNINGS_AS_ERRORS=ON', '-DMESH_CHECK_REGISTRATIONS=ON', '-DMESH_BUILD_BENCHMARKS=ON')
    run('cmake', '--build', build, '-j1')
    run('cmake', '--build', build, '--target', 'mesh_registry_dump', '-j1')
    run(build / 'mesh_registry_dump', output=work / 'registry.txt')
    run('ctest', '--test-dir', build, '-j1', '-V', output=work / 'replay.txt')
    run(py, 'tools/mesh_registration_checks.py', work / 'registry.txt', work / 'replay.txt',
        '--require-oracles', '--matrix', work / 'matrix.json')
    run(py, 'tools/mesh_registry_docs.py', build / 'mesh_registry_dump', '--check')
    run(py, 'benchmarks/run.py', '--binary', build / 'mesh_benchmark', '--full' if full else '--quick',
        '--json', work / 'benchmark.json')
    run(py, 'benchmarks/inventory/catalogue.py', '--registry', work / 'registry.txt',
        '--matrix', work / 'matrix.json', '--report', work / 'benchmark.json')
    if full:
        run('cmake', '--build', build, '--target', 'mesh_pin_checks', '-j1')
        run(py, 'benchmarks/run.py', '--binary', build / 'mesh_benchmark', '--registrations',
            '--json', work / 'registrations.json')
        run(py, 'benchmarks/inventory/catalogue.py', '--registry', work / 'registry.txt',
            '--matrix', work / 'matrix.json', '--registration-report', work / 'registrations.json')
    run(py, 'tools/build_manual.py', '--output', work / 'html')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--full', action='store_true', help='run all benchmark seeds')
    args = parser.parse_args()
    dest = ROOT / 'build/prerelease'
    dest.mkdir(parents=True, exist_ok=True)
    # Verify the extracted archive, so accidental dependencies on unshipped
    # files fail before the previous local packages are replaced.
    with tempfile.TemporaryDirectory(dir=dest) as temp:
        work = Path(temp)
        package = source_package(ROOT, work)
        with ZipFile(package) as source_zip:
            source_zip.extractall(work)
        verify(work / SOURCE, work, args.full)
        html = work / 'html'
        archive(work, html, MANUAL, (p for p in html.rglob('*') if p.is_file()))
        for pattern in ('*.zip', '*.zip.sha256', '*.json', '*.txt'):
            for file in work.glob(pattern):
                file.replace(dest / file.name)
    print('Verified private release in', dest)


if __name__ == '__main__':
    main()
