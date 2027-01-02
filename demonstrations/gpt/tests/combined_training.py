"""Check the full training record and recover a CPU model from the final state."""

from hashlib import sha256
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile


def verify(ok, message):
    if not ok:
        raise ValueError(message)


def check(binary, data, state, cpu, log):
    text = data.read_bytes()
    raw = state.read_bytes()
    verify(len(raw) == 9990528 and raw[:8] == b"MGPTTR02", "training record length or tag")
    verify(struct.unpack_from("<12IQ", raw, 8) ==
           (3, 499520, 0, 17, 17, 15652, 4, 0, 1001729, 256, 1, 0, 1115394),
           "wrong model or terminal cursor")
    verify(raw[64:96] == sha256(text).digest(), "corpus identity")
    verify(raw[-32:] == sha256(raw[:-32]).digest(), "training state digest")
    verify(raw[96:96 + 4 * 499520] == cpu.read_bytes()[8:-32], "inference weight mismatch")
    record = log.read_text().splitlines()
    initial = [float(line[8:]) for line in record if line.startswith("initial=")]
    verify(len(initial) == 1, "expected one initial loss")
    epochs = [dict(field.split("=") for field in line.split()) for line in record
              if line.startswith("pass=")]
    verify(len(epochs) == 4, "missing pass")
    for i, entry in enumerate(epochs, 1):
        verify([int(entry[k]) for k in ("pass", "steps", "targets")] ==
               [i, 3913 * i, 3913 * 256 * i], "pass address mismatch")
    final = float(epochs[-1]["validation"])
    verify(0 < final < initial[0], "held-out loss did not improve")
    reported = [int(re.match(r"step=(\d+)", line)[1]) for line in record if line.startswith("step=")]
    verify(reported == [1] + list(range(64, 15653, 64)), "incomplete training log")
    with tempfile.TemporaryDirectory(dir=binary) as directory:
        output = Path(directory) / "recovered.cpu"
        # Use a copy so this test can never update the supplied restart.
        copy = Path(directory) / "saved"
        copy.write_bytes(raw)
        report = subprocess.run([binary / "train", data, output, copy], capture_output=True,
                                text=True, check=True).stdout
        verify("resumed=15652 cursor=0" in report and output.read_bytes() == cpu.read_bytes(),
               "final restart mismatch")
        for offset, value in [(28, 15651), (24, 29), (40, 1001728)]:
            altered = bytearray(raw[:-32])
            struct.pack_into("<I", altered, offset, value)
            copy.write_bytes(altered + sha256(altered).digest())
            output.write_bytes(b"preserve")
            attempt = subprocess.run([binary / "train", data, output, copy], capture_output=True)
            verify(attempt.returncode == 1 and output.read_bytes() == b"preserve", "invalid resume")
    print(f"passes=4 updates=15652 targets=4006912 full_validation={initial[0]:.12f}->{final:.12f}")
    print("terminal cursor, original loader, model recovery and invalid restarts passed")


if __name__ == "__main__":
    check(*(Path(arg).resolve() for arg in sys.argv[1:]))
