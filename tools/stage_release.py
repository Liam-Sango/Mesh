"""Assemble checked release downloads locally. This tool never uploads files."""
import argparse
import json
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory

from mesh_version import parse_version
from verify_release import ROOT, checkout_git, checksum, clean_revision, read_json


SOURCE_SUFFIXES = ('source.zip', 'source.tar.gz', 'manual.zip')
BINARY_SUFFIXES = ('linux-x86_64.tar.gz', 'macos-arm64.tar.gz', 'windows-x64.zip')


# The hosted verification job delivers a manifest with the public archives.
# Reject partial evidence before staging, even if its top-level status is green.
REQUIRED_CHECKS = (
    'source_snapshot', 'layout_and_abi', 'readme_calculation',
    'static_make_and_installed_examples', 'static_c_and_cxx_headers',
    'rc1_linked_consumer', 'shared_ctest_and_installed_consumer',
    'registry_and_oracle_replay', 'family_benchmarks', 'registration_pin_checks',
    'registration_benchmarks', 'manual',
)


def check_qualification(result):
    checks = result.get('checks', {})
    for name in REQUIRED_CHECKS:
        if checks.get(name) != 'passed':
            raise ValueError(f'Missing or unsuccessful release check: {name}')
    counts = result.get('counts', {})
    for key, minimum in (('ctest_tests_passed', 1), ('replay_fixtures', 394),
                         ('oracle_receipts', 394), ('oracle_checks', 394)):
        if type(counts.get(key)) is not int or counts[key] < minimum:
            raise ValueError(f'Incomplete release evidence: {key}')
    families = counts.get('family_benchmarks', {})
    pins = counts.get('registration_benchmarks', {})
    if (counts.get('specialists') != 100 or families.get('specialists') != 100
            or families.get('mode') != 'full' or pins.get('registrations') != 394
            or any(counts.get(field) != 394 for field in
                   ('registrations', 'available_registrations', 'replayed_registrations'))):
        raise ValueError('Incomplete specialist or registration evidence')


def check_hosted_ci(run, commit, branch=None):
    """Check the push workflow independently of the Linux package manifest."""
    if (not isinstance(run, dict) or run.get('path') != '.github/workflows/ci.yml'
            or run.get('event') != 'push' or run.get('head_sha') != commit
            or not run.get('head_branch') or (branch is not None and run['head_branch'] != branch)
            or run.get('status') != 'completed' or run.get('conclusion') != 'success'
            or any(type(run.get(k)) is not int or run[k] < 1 for k in ('id', 'run_attempt'))):
        raise ValueError('A successful ci.yml push run for the selected revision is required')


def stage(bundle, destination, binaries, commit, version):
    _, distribution = parse_version(version)
    prefix = f'Mesh-{version}-'
    sources = tuple(prefix + suffix for suffix in SOURCE_SUFFIXES)
    expected_binaries = {prefix + suffix for suffix in BINARY_SUFFIXES}
    manifest = read_json(bundle / 'manifest.json')
    result = manifest['verification']
    if (manifest['distribution'] != distribution or manifest['versions']['candidate'] != version
            or manifest['source']['commit'] != commit or not manifest['source']['tracked_tree_clean']
            or result['status'] != 'passed' or result['profile'] != 'full'):
        raise ValueError('A full verified bundle matching this checkout is required')
    check_qualification(result)
    receipt = bundle / 'hosted-ci.json'
    if not receipt.is_file():
        raise ValueError('Missing hosted-ci.json from the release workflow')
    check_hosted_ci(read_json(receipt), commit)
    if len(binaries) != len(expected_binaries) or {p.name for p in binaries} != expected_binaries:
        raise ValueError('Supply exactly one static package from each release runner')
    if destination.exists():
        raise FileExistsError(destination)
    # Copy only named downloads. Private logs and local build settings stay in the bundle.
    with TemporaryDirectory(dir=destination.parent) as scratch:
        output = Path(scratch) / 'downloads'
        output.mkdir()
        assets = {}
        for path in [*(bundle / name for name in sources), *sorted(binaries, key=lambda p: p.name)]:
            copy = output / path.name
            shutil.copyfile(path, copy)
            digest = checksum(copy)
            if path.name in sources:
                expected = manifest['artifacts'][path.name]['sha256']
            else:
                if Path(str(path) + '.commit').read_text().strip() != commit:
                    raise ValueError(f'Wrong source revision for {path.name}')
                expected = digest
            sidecar = Path(str(path) + '.sha256').read_text().split()
            if digest != expected or sidecar != [digest, path.name]:
                raise ValueError(f'Invalid checksum for {path.name}')
            assets[path.name] = {'sha256': digest, 'bytes': copy.stat().st_size}
        public = {'tag': f'v{version}', 'commit': commit, 'license': 'MIT', 'artifacts': assets}
        record = output / 'manifest.json'
        record.write_text(json.dumps(public, indent=2) + '\n', encoding='utf-8')
        sums = ''.join(f'{checksum(p)}  {p.name}\n' for p in sorted(output.iterdir()))
        (output / 'SHA256SUMS').write_bytes(sums.encode('ascii'))
        output.rename(destination)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('bundle', type=Path)
    parser.add_argument('destination', type=Path)
    parser.add_argument('binaries', type=Path, nargs=len(BINARY_SUFFIXES))
    args = parser.parse_args()
    git = checkout_git(ROOT)
    revision = clean_revision(git)
    version = git('show', f'{revision}:VERSION').decode('utf-8').removesuffix('\n').removesuffix('\r')
    stage(args.bundle, args.destination, args.binaries, revision, version)
    print(f'Staged verified downloads in {args.destination}')
