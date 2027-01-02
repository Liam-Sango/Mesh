"""Run disjoint Combined readers and enforce workload and byte identity."""

import argparse
from collections import Counter
from hashlib import sha256
from pathlib import Path
import re
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
COUNT = 499520
SAMPLE = [173, 165, 176] * 2
LENGTHS = {"preview": [53], "excerpt": [8], "infer": SAMPLE,
           "adapt": [256] * 8, "validate": [256] * 4}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def digest(path):
    h = sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def match(left, right, description):
    with left.open("rb") as a, right.open("rb") as b:
        offset = 0
        while True:
            x, y = a.read(1024 * 1024), b.read(1024 * 1024)
            if x != y:
                first = next((i for i, pair in enumerate(zip(x, y)) if pair[0] != pair[1]),
                             min(len(x), len(y)))
                raise ValueError(f"{description} differs at byte {offset + first}")
            if not x:
                break
            offset += len(x)
    require(offset, f"{description} was empty")
    print(f"matched={description} bytes={offset} sha256={digest(left)}")


def run(*args):
    result = subprocess.run(args, text=True, stdout=subprocess.PIPE, check=True)
    print(result.stdout, end="")
    return result.stdout


def count(report, key, cast=int):
    values = re.findall(rf"(?:^| ){key}=([0-9.]+)(?=\s|$)", report, re.MULTILINE)
    require(len(values) == 1, f"expected one {key} in reader report")
    return cast(values[0])


def check_work(route, job, report, trace, totals):
    lengths = LENGTHS[job]
    n = sum(lengths)
    edges = sum(k * (k + 1) // 2 for k in lengths)
    trained = job in ("adapt", "excerpt")
    steps = len(lengths) if trained else 0
    draws = {"preview": 48, "infer": 960}.get(job, 0)
    expected = dict(rows=n, scores=9 * edges, maps=480 * n, decisions=draws)
    if route == "mesh":
        expected.update(lifts=0, calls=11 * n, plans=max(lengths) + 2, imports=11 * max(1, steps),
                        saved_dots=36 * edges if trained else 0, fresh_dots=0,
                        saved_middles=4 * n if trained else 0, fresh_middles=0)
    else:
        expected.update(lifts=9 * (n + edges), calls=0, plans=0, imports=0,
                        fresh_dots=36 * edges if trained else 0, saved_dots=0,
                        fresh_middles=4 * n if trained else 0, saved_middles=0)
    for key, value in expected.items():
        require(count(report, key) == value, f"bad {route} {job} {key}")
    scaled = count(report, "scaled")
    # Nine scores and 16 attention distributions per causal edge. Each
    # scaled probability adds (column, mantissa, exponent) after its row.
    doubles = 25 * edges + (480 + 6 * 96 + 512 + 1) * n + 3 * scaled
    doubles += (4 * COUNT + 2) * steps + (len(lengths) if job == "validate" else 0)
    size = 8 * doubles + 5 * draws + 8 * steps + (4096 if draws else 0)
    require(trace.stat().st_size == count(report, "trace_bytes") == size, "incomplete trace")

    # Nominal changed operations only. The conventional reader shares
    # 512 subproducts per lift. The original Lean stream counts 3*N.
    lift = 2 * 256 + 65536
    if route == "mesh":
        products = (92160 * n + 1908 * edges if trained else 30720 * n + 612 * edges)
    else:
        products = 9 * ((1024 + lift) * n + (1024 + lift + 65536) * edges) + 221184 * n
        if trained:
            products += 9 * (2048 * n + 208 * edges) + 53760 * n
    total = totals[route]
    total.update(expected)
    total.update(edges=edges, scaled=scaled, trace_bytes=size, products=products,
                 cpu=count(report, "cpu_s", float), wall=count(report, "wall_s", float))
    total["peak_kib"] = max(total["peak_kib"], count(report, "peak_kib"))


def replay(binary, source, destination, corpus, compare):
    totals = {"ordinary": Counter(), "mesh": Counter()}
    before = destination / "before.mesh"
    after = destination / "after.mesh"
    restored = destination / "restored.cpu"
    control = destination / "control.cpu"

    probes = {}

    def pair(label, job, cpu, mesh):
        for route, model, updated, output in (("ordinary", cpu, control, left),
                                               ("mesh", mesh, after, right)):
            args = [binary / route, job, model, output]
            if job in ("adapt", "validate"):
                args.append(corpus)
            if job in ("adapt", "excerpt"):
                args.append(updated)
            report = run(*args)
            check_work(route, job, report, output, totals)
        match(left, right, label + "-" + job)
        if job in ("infer", "preview"):
            with left.open("rb") as stream:
                stream.seek(-4096, 2)
                probes[label] = struct.unpack("=512d", stream.read(4096))

    with tempfile.TemporaryDirectory(dir=destination) as scratch:
        tmp = Path(scratch)
        left, right = tmp / "ordinary", tmp / "mesh"
        run(binary / "convert", "pack", source, before)
        run(binary / "convert", "unpack", before, tmp / "original")
        match(source, tmp / "original", "original")
        if compare:
            match(before, ROOT / "datasets/shakespeare.mesh", "checkout-before")
        if not corpus:
            # Force a redundant public operation with unchanged outputs.
            extra = subprocess.run([binary / "repeat-check", "preview", before, right],
                                   capture_output=True, text=True)
            require(extra.returncode == 1 and "w.calls==meter.tiles" in extra.stderr,
                    "redundant contraction escaped the resource gate")
            print("redundant contraction refused at tile count")
        pair("before", "infer" if corpus else "preview", source, before)
        if corpus:
            pair("before", "validate", source, before)
        pair("update", "adapt" if corpus else "excerpt", source, before)
        run(binary / "convert", "unpack", after, restored)
        match(restored, control, "updated-ordinary")
        run(binary / "convert", "pack", restored, tmp / "repacked")
        match(after, tmp / "repacked", "updated-mesh")
        if compare and corpus:
            for name in (restored, after):
                match(name, ROOT / "datasets/roundtrip" / name.name, "checkout-" + name.name)
        changes(source, restored)
        pair("after", "infer" if corpus else "preview", restored, after)
        if corpus:
            pair("after", "validate", restored, after)

    for start, name in [(0, "logits"), (256, "probabilities")]:
        diff = [abs(probes["after"][i] - probes["before"][i]) for i in range(start, start+256)]
        require(max(diff) > 0, "no change to learned " + name)
        print(f"prompt=[ROMEO:] updated_{name}={sum(d > 0 for d in diff)}/256 max_change={max(diff):.12g}")
    for route, total in totals.items():
        print(f"total={route}", *(f"{k}={round(v, 4)}" for k, v in total.items()))
    print("operator_slots=4294967296 factors=1024 reduction=4194304 heads=9 "
          "logical_bytes_at_4=154618822656 factor_bytes_at_4=36864")
    print(f"changed_product_ratio={totals['ordinary']['products']/totals['mesh']['products']:.3f}")


def changes(before, after):
    a, b = before.read_bytes()[8:-32], after.read_bytes()[8:-32]
    require(len(a) == len(b) == 4 * COUNT, "bad CPU payload")

    def changed(start, count):
        return sum(a[i:i + 4] != b[i:i + 4] for i in range(4 * start, 4 * (start + count), 4))

    axes = [changed(490304 + 256 * i, 256) for i in range(36)]
    terms = [changed(109440 + 416 * i + off, size)
             for i in range(4) for off, size in [(0, 128), (128, 288)]]
    require(min(axes + terms) > 0, "stale structured checkpoint")
    print(f"changed={changed(0, COUNT)} attention={sum(axes)}/9216 maps={sum(terms)}/1664")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("source", type=Path)
    parser.add_argument("--corpus", type=Path)
    parser.add_argument("--compare-checkout", action="store_true")
    parser.add_argument("--output", type=Path, help="new directory for converted images")
    args = parser.parse_args()
    if args.output:
        args.output.mkdir()
        replay(args.binary, args.source, args.output, args.corpus, args.compare_checkout)
    else:
        with tempfile.TemporaryDirectory(dir=args.binary) as scratch:
            replay(args.binary, args.source, Path(scratch), args.corpus, args.compare_checkout)


if __name__ == "__main__":
    main()
