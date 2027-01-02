"""Check the standalone Combined oracle against exact rationals and store seams."""

import ctypes
from fractions import Fraction
import math
import os
from pathlib import Path
import random
import shlex
import struct
import subprocess
import tempfile


DOUBLE_POINTER = ctypes.POINTER(ctypes.c_double)
FLOAT_MAX = float.fromhex("0x1.fffffep+127")
FLOAT_MIN = float.fromhex("0x1p-126")
DOUBLE_MIN = float.fromhex("0x1p-1074")


def binary32(value):
    return struct.unpack("<f", struct.pack("<f", value))[0]


def rounded_rational(value):
    if abs(value) > FLOAT_MAX:
        return math.nan
    # A binary64 estimate locates the neighbouring float cells. Select
    # among them by exact distance to avoid rounding through binary64.
    estimate = struct.unpack("<I", struct.pack("<f", float(abs(value))))[0]
    candidates = range(max(0, estimate - 1), min(0x7F7FFFFF, estimate + 1) + 1)
    magnitude = abs(value)

    def float_value(bits):
        return struct.unpack("<f", struct.pack("<I", bits))[0]

    closest = min(candidates, key=lambda bits: (
        abs(Fraction(float_value(bits)) - magnitude), bits & 1
    ))
    return -float_value(closest) if value < 0 and closest else float_value(closest)


def array(values):
    return (ctypes.c_double * len(values))(*values)


class Oracle:
    def __init__(self, path):
        library = ctypes.CDLL(str(path))
        self._score = library.expanded_score
        self._score.argtypes = [DOUBLE_POINTER] * 3
        self._score.restype = ctypes.c_double
        self._map = library.expanded_map
        self._map.argtypes = [ctypes.c_int] + [DOUBLE_POINTER] * 3
        self._map.restype = None

    def score(self, q, k, w):
        return self._score(array(q), array(k), array(w))

    def mapping(self, down, w, x):
        y = array([0] * (96 if down else 384))
        self._map(down, array(w), array(x), y)
        return list(y)


def check(actual, expected, name):
    same = math.isnan(actual) if math.isnan(expected) else actual == expected
    if expected == 0:
        same = same and math.copysign(1, actual) == 1
    if not same:
        raise AssertionError(f"{name}: expected {expected.hex()}, got {actual.hex()}")


def checks_at_seams(oracle):
    q, k, w = [0.0] * 64, [0.0] * 64, [0.0] * 1024
    for a in range(4):
        q[a * 16] = k[a * 16] = 1.0
        w[a * 256] = 4.0

    check(oracle.score(q, k, w), 1.0, "score at 1")
    k[1] = 1.0
    w[1] = 2.0 ** -22
    check(oracle.score(q, k, w), 1.0, "score midpoint, lower even")
    w[1] = 3.0 * 2.0 ** -22
    check(oracle.score(q, k, w), 1 + 2.0 ** -22, "score midpoint, upper even")
    w[1], w[2], k[2] = 2.0 ** -22, 4.0, DOUBLE_MIN
    check(oracle.score(q, k, w), 1 + 2.0 ** -23, "score just above midpoint")
    w[256] = -4.0
    check(oracle.score(q, k, w), -1 - 2.0 ** -23, "negative score just below midpoint")
    check(oracle.score([1.0] * 64, [1.0] * 64, [FLOAT_MAX] * 1024),
          math.nan, "score beyond largest finite binary32")

    w, x = [0.0] * 832, [0.0] * 384
    w[0] = w[128] = w[416] = w[544] = 1.0
    x[0] = 2.0 ** -151
    check(oracle.mapping(False, w, x)[0], 0.0, "up map zero/subnormal tie")
    x[0] = -3.0 * 2.0 ** -151
    check(oracle.mapping(True, w, x)[0], -2.0 ** -148, "down map negative subnormal tie")
    x[0] = 2.0 ** -127 - 2.0 ** -151
    check(oracle.mapping(False, w, x)[0], FLOAT_MIN, "up map subnormal/normal tie")
    w[416] = -1.0
    x[0] = float.fromhex("0x1.fffffffffffffp+1023")
    check(oracle.mapping(True, w, x)[0], 0.0, "down map exact cancellation")
    w[543] = w[831] = 1.0
    x[95] = 0.5
    x[383] = 1.0 + 2.0 ** -24
    check(oracle.mapping(False, w, x)[383], 0.5, "last up map entry")
    check(oracle.mapping(True, w, x)[95], 1.0, "last down map entry at a midpoint")


def checks_against_rationals(oracle):
    rng = random.Random(23081)
    for case in range(24):
        q = [math.tanh(rng.gauss(0, 0.5)) for _ in range(64)]
        k = [math.tanh(rng.gauss(0, 0.5)) for _ in range(64)]
        w = [binary32(rng.uniform(-0.25, 0.25)) for _ in range(1024)]
        q_exact, k_exact, w_exact = ([Fraction(v) for v in row] for row in (q, k, w))
        score = math.prod(
            sum(
                q_exact[16 * a + i] * w_exact[256 * a + 16 * i + j] * k_exact[16 * a + j]
                for i in range(16) for j in range(16)
            )
            for a in range(4)
        ) / 256
        check(oracle.score(q, k, w), rounded_rational(score), f"random score {case}")

    for down in (False, True):
        a, b, c, e = (16, 24, 8, 12) if down else (8, 12, 16, 24)
        w = [binary32(rng.uniform(-0.25, 0.25)) for _ in range(832)]
        x = [rng.gauss(0, 1) for _ in range(a * b)]
        w_exact, x_exact = ([Fraction(v) for v in row] for row in (w, x))
        actual = oracle.mapping(down, w, x)
        for u in range(c):
            for v in range(e):
                entry = sum(
                    w_exact[416 * r + u * a + i]
                    * w_exact[416 * r + 128 + v * b + j]
                    * x_exact[i * b + j]
                    for r in range(2) for i in range(a) for j in range(b)
                )
                check(actual[u * e + v], rounded_rational(entry), f"map entry {down, u, v}")


def main():
    source = Path(__file__).resolve().parents[1] / "reference/roundtrip/expanded.c"
    with tempfile.TemporaryDirectory(prefix="combined-expanded-") as directory:
        library = Path(directory) / "expanded.so"
        compiler = shlex.split(os.environ.get("CC", "cc"))
        subprocess.run([
            *compiler, "-std=c11", "-O2", "-Wall", "-Wextra", "-Wpedantic",
            "-Werror", "-ffp-contract=off", "-fPIC", "-shared",
            str(source), "-lm", "-o", str(library),
        ], check=True)
        oracle = Oracle(library)
        checks_at_seams(oracle)
        checks_against_rationals(oracle)
    print("Combined oracle passed 12 seam probes, 24 rational scores, and 480 rational map entries")


if __name__ == "__main__":
    main()
