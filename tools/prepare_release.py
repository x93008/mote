"""Verify all six native archives before creating a GitHub Release."""

import argparse
import hashlib
import json
from pathlib import Path
import tarfile


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def prepare(directory, commit):
    directory = directory.resolve()
    archives = sorted(directory.glob("mote-*.tar.gz"))
    if len(archives) != 6:
        raise ValueError(f"Expected six native archives, found {len(archives)}")
    variants = set()
    architectures = {}
    assets = []
    for archive in archives:
        checksum = archive.with_name(archive.name + ".sha256")
        fields = checksum.read_text(encoding="ascii").split()
        if fields != [digest(archive), archive.name]:
            raise ValueError(f"Archive checksum mismatch: {archive.name}")
        with tarfile.open(archive) as source:
            manifest = json.load(source.extractfile("mote/manifest.json"))
            platform = manifest["platform"]
            architecture = manifest["architecture"]
            kind = manifest["library_type"]
            if manifest["commit"] != commit:
                raise ValueError(f"Wrong source commit: {archive.name}")
            if archive.name != f"mote-{platform}-{architecture}-{kind}.tar.gz":
                raise ValueError(f"Archive name does not match manifest: {archive.name}")
            if (platform, kind) in variants:
                raise ValueError("Duplicate platform/library variant")
            variants.add((platform, kind))
            architectures.setdefault(platform, set()).add(architecture)
            for name, metadata in manifest["files"].items():
                data = source.extractfile("mote/" + name).read()
                if len(data) != metadata["bytes"] or hashlib.sha256(data).hexdigest() != metadata["sha256"]:
                    raise ValueError(f"Installed file checksum mismatch: {name}")
        for path in (archive, checksum):
            assets.append({"name": path.name, "bytes": path.stat().st_size, "sha256": digest(path)})
    expected = {(platform, kind) for platform in ("Windows", "macOS", "Linux") for kind in ("static", "shared")}
    if variants != expected or any(len(values) != 1 for values in architectures.values()):
        raise ValueError("Release requires static/shared builds for all three platforms")
    plan = {"commit": commit, "assets": assets}
    (directory / "release-plan.json").write_text(json.dumps(plan, indent=2) + "\n", encoding="utf-8")
    print(f"PASS: six archive manifests, all installed files, and {len(assets)} release assets verified")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--directory", type=Path, required=True)
    parser.add_argument("--commit", required=True)
    args = parser.parse_args()
    prepare(args.directory, args.commit)
