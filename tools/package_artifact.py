"""Validate and archive a CMake install tree, preserving executable permissions."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import tarfile


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def package(args):
    prefix = args.prefix.resolve()
    output = args.output.resolve()
    if output == prefix or prefix in output.parents:
        raise ValueError("Archive output must be outside the install tree")
    if not re.fullmatch(r"[0-9a-fA-F]{40}", args.commit):
        raise ValueError("An exact 40-character source commit is required")
    for value in (args.platform, args.arch):
        if not re.fullmatch(r"[A-Za-z0-9_.-]+", value):
            raise ValueError("Invalid platform/architecture name")
    if args.platform not in ("Linux", "Windows", "macOS"):
        raise ValueError("Unsupported platform")

    windows = args.platform == "Windows"
    required = [prefix / "include" / "mote" / name for name in
                ("window.hpp", "webview.hpp", "native_handle.hpp", "window_export.hpp", "webview_export.hpp")]
    required += [prefix / "examples" / (name + (".exe" if windows else "")) for name in
                 ("mote_window_demo", "mote_browser_demo", "mote_ipc_demo", "mote_frameless_tray_demo")]
    for path in required:
        if not path.is_file() or path.stat().st_size == 0:
            raise ValueError(f"Missing or empty install output: {path}")
    build_info_path = prefix / "share" / "mote" / "build-info.json"
    build_info = json.loads(build_info_path.read_text(encoding="utf-8"))
    if build_info["library_type"] != args.library_type:
        raise ValueError("Requested artifact type does not match the installed build")
    for module in ("window", "webview"):
        if windows:
            pattern = f"mote_{module}.lib"
        elif args.library_type == "static":
            pattern = f"libmote_{module}.a"
        elif args.platform == "Linux":
            pattern = f"libmote_{module}.so*"
        else:
            pattern = f"libmote_{module}*.dylib"
        if not any(path.is_file() and path.stat().st_size for path in prefix.rglob(pattern)):
            raise ValueError(f"Missing {args.library_type} library: {pattern}")
        if windows and args.library_type == "shared":
            for directory in ("bin", "examples"):
                if not (prefix / directory / f"mote_{module}.dll").is_file():
                    raise ValueError(f"Missing shared-library DLL in {directory}")
    if not any(prefix.rglob("MoteConfig.cmake")):
        raise ValueError("Missing installed CMake package configuration")
    if windows:
        if any(prefix.rglob("WebView2Loader.dll")):
            raise ValueError("WebView2 loader must be linked statically, not shipped as a DLL")
        if args.library_type == "static" and not (prefix / "lib" / "WebView2LoaderStatic.lib").is_file():
            raise ValueError("Missing static WebView2 loader for SDK consumers")
        for name in ("WebView2-SDK-LICENSE.txt",):
            path = prefix / "examples" / name
            if not path.is_file() or not path.stat().st_size:
                raise ValueError(f"Missing WebView2 runtime file: {name}")
    else:
        for path in required[-4:]:
            if not os.access(path, os.X_OK):
                raise ValueError(f"Example is not executable: {path}")

    root = Path(__file__).resolve().parents[1]
    shutil.copyfile(root / "docs" / "artifacts.md", prefix / "README.md")
    files = {}
    for path in sorted(prefix.rglob("*")):
        if path.is_file() and path.name != "manifest.json":
            files[path.relative_to(prefix).as_posix()] = {
                "bytes": path.stat().st_size, "sha256": sha256(path)
            }
    manifest = {
        "commit": args.commit,
        "platform": args.platform,
        "architecture": args.arch,
        "library_type": args.library_type,
        "build": build_info,
        "host_os": platform.platform(),
        "runner_image": os.environ.get("ImageOS"),
        "runner_image_version": os.environ.get("ImageVersion"),
        "run_id": os.environ.get("GITHUB_RUN_ID"),
        "files": files,
    }
    (prefix / "manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    output.mkdir(parents=True, exist_ok=True)
    name = f"mote-{args.platform}-{args.arch}-{args.library_type}.tar.gz"
    archive = output / name
    # A tar inside the Actions zip preserves Unix executable bits after download.
    with tarfile.open(archive, "w:gz") as target:
        target.add(prefix, arcname="mote")
    checksum = sha256(archive)
    (output / (name + ".sha256")).write_text(f"{checksum}  {name}\n", encoding="ascii")
    print(json.dumps({"archive": str(archive), "bytes": archive.stat().st_size,
                      "sha256": checksum, "files": len(files)}, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--prefix", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--platform", required=True)
    parser.add_argument("--arch", required=True)
    parser.add_argument("--library-type", choices=("static", "shared"), required=True)
    parser.add_argument("--commit", required=True)
    package(parser.parse_args())
