"""Durable, ordered campaign receipts. Recompute decisions on every resume."""
from contextlib import contextmanager
from pathlib import Path
import platform
import sys
import time

from inventory.catalogue import read_json, require
from reporting.contracts import digest
from reporting.evidence import fingerprint, publish


def remaining(args):
    """Start the slice at the first new attempt, after validating saved evidence."""
    if getattr(args, "journal", None) and args.journal.replaying():
        return True
    if args.end is None:
        args.end = time.monotonic() + args.seconds
    return time.monotonic() < args.end


@contextmanager
def locked_directory(output, resume):
    """Never let two collectors schedule the same attempt."""
    require(sys.platform == "linux", "guarded qualification requires Linux")
    import fcntl  # The guarded collector requires Linux.
    if not resume:
        output.mkdir(parents=True, exist_ok=False)
    with (output / ".lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield


def identity(args):
    """Freeze even executables which have not yet contributed a measurement."""
    root = Path(__file__).resolve().parents[1]
    # Generated evidence may live below benchmarks/ and grows between slices.
    output = args.output.resolve()
    sources = {str(p.relative_to(root)): fingerprint(p) for p in root.rglob("*")
               if p.suffix in (".py", ".json", ".list") and "baselines" not in p.parts
               and output not in p.parents}
    builds, libraries = {}, {}
    for side in ("baseline", "candidate"):
        program = getattr(args, side)
        parent = program.parent
        files = [program, *parent.glob("mesh_pin_*")]
        if side == "candidate":
            files.append(parent / "mesh_benchmark_paired_control")
        link = parent / "mesh_pin_link.txt"
        target = link.read_text().strip() if link.exists() else None
        if target and target != "static":
            files.append(Path(target))
        builds[side] = {str(p): fingerprint(p) for p in files}
        if target:
            libraries[side] = "static" if target == "static" else builds[side][str(Path(target))]
    return dict(builds=builds, libraries=libraries, python=sys.version, platform=platform.platform(),
                host=platform.node(), boot=Path("/proc/sys/kernel/random/boot_id").read_text().strip(),
                runner=digest(sources), runner_sha256=sources["registrations/report.py"])


def contents(folder):
    """Bind logs, raw samples, host telemetry and window sidecars to the receipt."""
    return digest({p.name: fingerprint(p) for p in folder.iterdir() if p.is_file()})


class Journal:
    """An atomic index plus one in-flight directory, replayed in schedule order."""

    def __init__(self, output, plan, resume):
        self.path = output / "checkpoint.json"
        self.cursor = 0
        if resume:
            self.state = read_json(self.path)
            require(self.state["plan"] == digest(plan), "campaign changed since checkpoint")
            require(not self.state.get("failed"), "invalid evidence cannot be resumed")
        else:
            self.state = dict(plan=digest(plan), sealed=[], pending=None)
            self.save()
        self.saved = len(self.state["sealed"])

    def save(self):
        publish(self.path, self.state)

    def replaying(self):
        return self.cursor < self.saved or self.state["pending"] is not None

    def begin(self, folder):
        if self.cursor < self.saved:
            entry = self.state["sealed"][self.cursor]
            require(entry["name"] == folder.name and contents(folder) == entry["digest"],
                    f"missing, changed or out-of-order checkpoint: {folder.name}")
            return "sealed"
        pending = self.state["pending"]
        if pending is not None:
            require(pending == folder.name, "interrupted attempt does not match schedule")
            folder.mkdir(exist_ok=True)
            return "interrupted"
        self.state["pending"] = folder.name
        self.save()
        folder.mkdir()
        return "new"

    def finish(self, folder):
        if self.cursor >= self.saved:
            require(self.state["pending"] == folder.name, "wrong checkpoint directory")
            self.state["sealed"].append(dict(name=folder.name, digest=contents(folder)))
            self.state["pending"] = None
            self.save()
        self.cursor += 1

    def fail(self):
        self.state["failed"] = True
        self.save()
