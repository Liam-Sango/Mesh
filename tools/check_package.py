"""Exercise a locally built static Mesh archive from a relocated C project."""
import argparse
import os
from pathlib import Path, PureWindowsPath
import shlex
import shutil
import stat
import subprocess
import tarfile
from tempfile import TemporaryDirectory
from zipfile import ZipFile

from mesh_version import NUMERIC, VERSION

ROOT = Path(__file__).resolve().parents[1]
CLIENT = """\
cmake_minimum_required(VERSION 3.20)
project(MeshArchiveConsumer LANGUAGES C)
find_package(Mesh @NUMERIC@ EXACT CONFIG REQUIRED PATHS "${mesh_prefix}" NO_DEFAULT_PATH)
get_target_property(kind Mesh::mesh TYPE)
if(NOT kind STREQUAL "STATIC_LIBRARY")
    message(FATAL_ERROR "Expected the static release library")
endif()
add_executable(consumer main.c)
target_link_libraries(consumer PRIVATE Mesh::mesh)
enable_testing()
add_test(NAME calculation COMMAND consumer)
"""


def extract(archive, folder):
    """Unpack regular CPack files only. Never follow links or overwrite paths."""
    def copy(name, stream):
        if PureWindowsPath(name).drive or '\\' in name or '..' in Path(name).parts or name.startswith('/'):
            raise ValueError(f'Unexpected archive path {name}')
        target = folder / name
        target.parent.mkdir(parents=True, exist_ok=True)
        with stream, target.open('xb') as output:
            shutil.copyfileobj(stream, output)

    if archive.suffix == '.zip':
        with ZipFile(archive) as package:
            for info in package.infolist():
                if stat.S_ISLNK(info.external_attr >> 16):
                    raise ValueError(f'Unexpected link {info.filename}')
                if not info.is_dir():
                    copy(info.filename, package.open(info))
    else:
        with tarfile.open(archive, 'r:gz') as package:
            for info in package:
                if info.isfile():
                    copy(info.name, package.extractfile(info))
                elif not info.isdir():
                    raise ValueError(f'Unexpected archive member {info.name}')
    prefix, = folder.iterdir()
    return prefix


def check_pkg_config(prefix, work):
    pc, = prefix.rglob('mesh.pc')
    env = dict(os.environ, PKG_CONFIG_PATH='', PKG_CONFIG_LIBDIR=str(pc.parent))
    subprocess.run(['pkg-config', f'--exact-version={NUMERIC}', 'mesh'], check=True, env=env)
    flags = subprocess.check_output(['pkg-config', '--static', '--cflags', '--libs', 'mesh'],
                                    env=env, text=True)
    binary = work / 'pkg-client'
    subprocess.run(['cc', '-std=c11', work / 'main.c', '-o', binary, *shlex.split(flags)], check=True)
    subprocess.run([binary], check=True)


def check(archive, config):
    with TemporaryDirectory(prefix='mesh-check-') as temp:
        work = Path(temp)
        prefix = extract(archive, work / 'extracted').rename(work / 'relocated Mesh')
        expected = {p.relative_to(ROOT / 'include') for p in (ROOT / 'include/mesh').rglob('*.h')}
        delivered = {p.relative_to(prefix / 'include') for p in (prefix / 'include').rglob('*.h')}
        if expected != delivered or not expected or (prefix / 'include/internal').exists():
            raise ValueError('Package public headers differ from the source inventory')
        docs = prefix / 'share/doc/Mesh'
        if (docs / 'VERSION').read_text(encoding='utf-8').strip() != VERSION:
            raise ValueError('Package release identity differs from VERSION')
        for header in expected:
            if (prefix / 'include' / header).read_bytes() != (ROOT / 'include' / header).read_bytes():
                raise ValueError(f'Package header differs from source: {header}')
        if (docs / 'LICENSE').read_bytes() != (ROOT / 'LICENSE').read_bytes():
            raise ValueError('Package license differs from the source license')
        shutil.copyfile(docs / 'examples/getting_started/vector_quickstart.c', work / 'main.c')
        (work / 'CMakeLists.txt').write_text(CLIENT.replace('@NUMERIC@', NUMERIC), encoding='utf-8')
        # Clear cached package hints so a developer install cannot hide missing files.
        env = {k: v for k, v in os.environ.items() if k not in ('Mesh_DIR', 'Mesh_ROOT', 'CMAKE_PREFIX_PATH')}
        build = work / 'build'
        subprocess.run(['cmake', '-S', work, '-B', build, f'-Dmesh_prefix={prefix.as_posix()}'],
                       check=True, env=dict(env, CMAKE_BUILD_TYPE=config))
        subprocess.run(['cmake', '--build', build, '--config', config, '--parallel', '1'], check=True)
        subprocess.run(['ctest', '--test-dir', build, '-C', config, '--output-on-failure',
                        '--no-tests=error'], check=True)
        if os.name != 'nt' and shutil.which('pkg-config'):
            check_pkg_config(prefix, work)
        print(f'Checked {archive.name} with {len(expected)} public headers')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('--config', default='Release')
    args = parser.parse_args()
    check(args.archive, args.config)
