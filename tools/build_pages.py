"""Build the current Pages manual and pinned historical editions without deploying."""
import json
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile

from build_manual import ROOT, build
from mesh_version import VERSION, parse_version, read_version


def archive_source(version, commit, directory):
    """Use tagged documentation and examples as data with today's renderer."""
    tag = f"v{version}"
    actual = subprocess.check_output(["git", "rev-parse", "--verify", f"refs/tags/{tag}^{{commit}}"],
                                     cwd=ROOT, text=True).strip()
    if not re.fullmatch("[0-9a-f]{40}", commit) or actual != commit:
        raise ValueError(f"Unexpected tag revision for {tag}")
    snapshot = directory / "source.zip"
    subprocess.run(["git", "archive", "--format=zip", "-o", snapshot, commit], cwd=ROOT, check=True)
    source = directory / "source"
    with ZipFile(snapshot) as archive:
        archive.extractall(source)
    # RC.1 predates VERSION. Future tags must also agree with the source.
    if version != "1.0.0-rc.1" and read_version(source) != version:
        raise ValueError(f"Release identity does not match {tag}")
    return source


def main():
    versions = json.loads((ROOT / "tools/manual_versions.json").read_text(encoding="utf-8"))
    # A release cannot embed its own commit ID. Include the current edition
    # at its permanent URL when the release tag points to this checkout.
    if VERSION not in versions:
        tag = f"v{VERSION}"
        tags = subprocess.check_output(["git", "tag", "--points-at", "HEAD", "--list", tag],
                                       cwd=ROOT, text=True).splitlines()
        if tag in tags:
            versions[VERSION] = subprocess.check_output(
                ["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    site = ROOT / "build/pages"
    # Publish only a complete new site. Do not carry removed files across builds.
    site.parent.mkdir(exist_ok=True)
    with TemporaryDirectory(dir=site.parent) as tmp:
        output = Path(tmp) / "site"
        editions = {"Current": output}
        for version in versions:
            parse_version(version)
            editions[f"v{version}"] = output / "versions" / f"v{version}"
        for directory in editions.values():
            directory.mkdir(parents=True, exist_ok=True)
            prefix = "../" * len(directory.relative_to(output).parts)
            links = []
            for label, folder in editions.items():
                index = folder / "index.html"
                links.append(f'<li><a href="{prefix}{index.relative_to(output).as_posix()}">{label}</a></li>')
            (directory / "versions.html").write_text(
                '<!doctype html><html lang="en"><meta charset="utf-8"><title>Mesh manuals</title>'
                '<h1>Mesh manuals</h1><ul>' + ''.join(links) + '</ul></html>\n', encoding="utf-8")
        for version, commit in versions.items():
            _, kind = parse_version(version)
            with TemporaryDirectory() as workspace:
                source = archive_source(version, commit, Path(workspace))
                folder = editions[f"v{version}"]
                build(folder, source_root=source, label=f"v{version} {kind}", editions=True)
        build(output, label=f"Current · {VERSION}", editions=True)
        for label, folder in editions.items():
            if not (folder / "index.html").is_file():
                raise ValueError(f"Missing manual for {label}")
        if site.exists():
            site.rename(Path(tmp) / "previous")
        output.rename(site)
    print(f"Built {len(editions)} manual editions under {site}")


if __name__ == "__main__":
    main()
