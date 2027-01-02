"""Check Combined image interoperability and reject invalid conversions."""

import hashlib
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


DIGEST_BYTES = 32


def invoke(binary, *args, succeeds=True):
    result = subprocess.run([binary, *args], capture_output=True, text=True, check=False)
    if (result.returncode == 0) != succeeds:
        raise AssertionError(
            f"{binary.name} {' '.join(map(str, args))} returned {result.returncode}\n"
            f"{result.stdout}{result.stderr}"
        )


def roundtrip(converter, checker, source, directory):
    directory.mkdir()
    mesh = directory / "packed.mesh"
    restored_cpu = directory / "restored.cpu"
    restored_mesh = directory / "restored.mesh"
    invoke(converter, "pack", source, mesh)
    invoke(checker, "compare", source, mesh)
    invoke(converter, "unpack", mesh, restored_cpu)
    assert source.read_bytes() == restored_cpu.read_bytes()
    invoke(converter, "pack", restored_cpu, restored_mesh)
    assert mesh.read_bytes() == restored_mesh.read_bytes()
    return mesh


def edit_word(data, offset, value):
    body = bytearray(data[:-DIGEST_BYTES])
    struct.pack_into("<I", body, offset, value)
    return body + hashlib.sha256(body).digest()


def malformed(converter, command, image, directory):
    body_offset = 8 if command == "pack" else 24
    data = image.read_bytes()
    cases = {
        "tag": edit_word(data, 0, 0),
        "infinity": edit_word(data, body_offset, 0x7F800000),
        "nan": edit_word(data, body_offset + 4, 0x7FC00000),
        "digest": data[:-1] + bytes([data[-1] ^ 1]),
        "truncated": data[:-1],
        "trailing": data + b"\0",
    }
    if command == "unpack":
        cases.update(
            family=edit_word(data, 8, 0),
            count=edit_word(data, 12, 499519),
            prompt=edit_word(data, 16, 1),
            stream=edit_word(data, 20, 18),
        )
    destination = directory / f"{command}-rejected"
    marker = b"pre-existing file"
    destination.write_bytes(marker)
    for name, invalid in cases.items():
        path = directory / f"{command}-{name}"
        path.write_bytes(invalid)
        invoke(converter, command, path, destination, succeeds=False)
        assert destination.read_bytes() == marker, name


def aliases(converter, command, source, directory):
    hard = directory / f"{command}-hard"
    soft = directory / f"{command}-soft"
    dangling = directory / f"{command}-dangling"
    os.link(source, hard)
    soft.symlink_to(source)
    missing_target = directory / f"{command}-missing"
    dangling.symlink_to(missing_target)
    expected = source.read_bytes()
    for destination in (source, hard, soft, dangling):
        invoke(converter, command, source, destination, succeeds=False)
        assert source.read_bytes() == expected
        assert not missing_target.exists()


def main(build, source):
    build, source = build.resolve(), source.resolve(strict=True)
    converter, checker = build / "convert", build / "image-check"
    with tempfile.TemporaryDirectory(prefix="combined-images-", dir=build) as scratch:
        directory = Path(scratch)
        seed = directory / "seed.cpu"
        invoke(checker, "generate", seed)
        roundtrip(converter, checker, seed, directory / "seed")
        mesh = roundtrip(converter, checker, source, directory / "input")
        malformed(converter, "pack", source, directory)
        malformed(converter, "unpack", mesh, directory)
        aliases(converter, "pack", seed, directory)
        aliases(converter, "unpack", mesh, directory)
    print("Combined image interoperability, inverses and refusals passed")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit(f"Usage: {sys.argv[0]} BUILD_DIRECTORY INPUT.cpu")
    main(*(Path(arg) for arg in sys.argv[1:]))
