"""Read Mesh's release identity and check the metadata required by external tools."""
import argparse
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
COMPONENT = r"(?:0|[1-9][0-9]*)"
RELEASE = re.compile(rf"({COMPONENT}\.{COMPONENT}\.{COMPONENT})(-rc\.[1-9][0-9]*)?")


def parse_version(text):
    match = RELEASE.fullmatch(text)
    if not match:
        raise ValueError(f"Expected MAJOR.MINOR.PATCH or MAJOR.MINOR.PATCH-rc.N, got {text!r}")
    return match[1], "prerelease" if match[2] else "stable"


def read_version(root):
    version = (root / "VERSION").read_text(encoding="utf-8").removesuffix("\n")
    parse_version(version)
    return version


VERSION = read_version(ROOT)
NUMERIC, DISTRIBUTION = parse_version(VERSION)


def metadata(root):
    """Only mirror fields that need a literal value before a build starts."""
    version = read_version(root)
    numeric, _ = parse_version(version)
    macros = dict(zip(("MAJOR", "MINOR", "PATCH"), (part + "u" for part in numeric.split("."))))
    macros["STRING"] = f'"{numeric}"'
    header = [(rf'^#define MESH_VERSION_{key} .+$', f'#define MESH_VERSION_{key} {value}')
              for key, value in macros.items()]
    return {
        "include/mesh/mesh.h": header,
        "CITATION.cff": [(r'^version: .+$', f'version: {version}')],
        "packaging/conan/conanfile.py": [(r'^    version = ".+"$', f'    version = "{version}"')],
        "packaging/vcpkg/ports/mesh/vcpkg.json": [
            (r'^  "version-semver": ".+",$', f'  "version-semver": "{version}",')],
    }


def check_metadata(root, *, write=False):
    changes = {}
    for name, fields in metadata(root).items():
        path = root / name
        original = text = path.read_text(encoding="utf-8")
        for pattern, value in fields:
            text, count = re.subn(pattern, value, text, flags=re.M)
            if count != 1:
                raise ValueError(f"{name} must have exactly one field matching {pattern}")
        if text != original:
            changes[name] = text
    if changes and not write:
        raise ValueError("VERSION mismatch in " + ", ".join(changes))
    for name, text in changes.items():
        (root / name).write_text(text, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--write", action="store_true", help="synchronize version literals from VERSION")
    action.add_argument("--print", choices=("version", "numeric", "distribution"))
    args = parser.parse_args()
    if args.print:
        print({"version": VERSION, "numeric": NUMERIC, "distribution": DISTRIBUTION}[args.print])
    else:
        check_metadata(ROOT, write=args.write)
        print(f"Mesh {VERSION} ({DISTRIBUTION}), library {NUMERIC}")
