"""Assemble checked prerelease downloads locally. This tool never uploads files."""
import argparse
import json
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory

from verify_release import ROOT, VERSION, checkout_git, checksum, read_json


PREFIX = f'Mesh-{VERSION}-'
SOURCES = tuple(PREFIX + name for name in ('source.zip', 'source.tar.gz', 'manual.zip'))
BINARIES = {PREFIX + name for name in ('linux-x86_64.tar.gz', 'macos-arm64.tar.gz', 'windows-x64.zip')}


def stage(bundle, destination, binaries, commit):
    manifest = read_json(bundle / 'manifest.json')
    result = manifest['verification']
    if (manifest['distribution'] != 'prerelease' or manifest['versions']['candidate'] != VERSION
            or manifest['source']['commit'] != commit or not manifest['source']['tracked_tree_clean']
            or result['status'] != 'passed' or result['profile'] != 'full'):
        raise ValueError('A full verified bundle matching this checkout is required')
    if len(binaries) != len(BINARIES) or {p.name for p in binaries} != BINARIES:
        raise ValueError('Supply exactly one static package from each release runner')
    if destination.exists():
        raise FileExistsError(destination)
    # Copy only named downloads. Private logs and local build settings stay in the bundle.
    with TemporaryDirectory(dir=destination.parent) as scratch:
        output = Path(scratch) / 'downloads'
        output.mkdir()
        assets = {}
        for path in [*(bundle / name for name in SOURCES), *sorted(binaries, key=lambda p: p.name)]:
            copy = output / path.name
            shutil.copyfile(path, copy)
            digest = checksum(copy)
            if path.name in SOURCES:
                expected = manifest['artifacts'][path.name]['sha256']
            else:
                if Path(str(path) + '.commit').read_text().strip() != commit:
                    raise ValueError(f'Wrong source revision for {path.name}')
                expected = digest
            sidecar = Path(str(path) + '.sha256').read_text().split()
            if digest != expected or sidecar != [digest, path.name]:
                raise ValueError(f'Invalid checksum for {path.name}')
            assets[path.name] = {'sha256': digest, 'bytes': copy.stat().st_size}
        public = {'tag': f'v{VERSION}', 'commit': commit, 'license': 'MIT', 'artifacts': assets}
        record = output / 'manifest.json'
        record.write_text(json.dumps(public, indent=2) + '\n', encoding='utf-8')
        sums = ''.join(f'{checksum(p)}  {p.name}\n' for p in sorted(output.iterdir()))
        (output / 'SHA256SUMS').write_bytes(sums.encode('ascii'))
        output.rename(destination)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('bundle', type=Path)
    parser.add_argument('destination', type=Path)
    parser.add_argument('binaries', type=Path, nargs=3)
    args = parser.parse_args()
    revision = checkout_git(ROOT)('rev-parse', '--verify', 'HEAD^{commit}').decode('ascii').strip()
    stage(args.bundle, args.destination, args.binaries, revision)
    print(f'Staged verified downloads in {args.destination}')
