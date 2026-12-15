"""Exercise installed binaries after moving the install tree and hiding the build tree."""

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile


def verify(prefix, build_dir):
    prefix = prefix.resolve()
    build_dir = build_dir.resolve()
    hidden = build_dir.with_name(build_dir.name + ".mote-hidden")
    executable = "mote_integration.exe" if os.name == "nt" else "mote_integration"
    if not (prefix / "examples" / executable).is_file():
        raise ValueError("Install the MoteVerification component before running this check")
    if hidden.exists():
        raise ValueError(f"Refusing to overwrite existing directory: {hidden}")
    environment = dict(os.environ)
    environment.pop("LD_LIBRARY_PATH", None)
    environment.pop("DYLD_LIBRARY_PATH", None)
    environment.pop("DYLD_FALLBACK_LIBRARY_PATH", None)
    with tempfile.TemporaryDirectory(prefix="mote-relocated-", dir=os.environ.get("RUNNER_TEMP")) as temporary:
        moved = Path(temporary) / "mote"
        shutil.move(str(prefix), moved)
        try:
            build_dir.rename(hidden)
            try:
                binary = moved / "examples" / executable
                for mode in ("window", "bridge"):
                    subprocess.run([str(binary), mode], cwd=binary.parent,
                                   env=environment, check=True, timeout=45)
                tray_example = binary.parent / ("mote_frameless_tray_demo.exe" if os.name == "nt" else "mote_frameless_tray_demo")
                if tray_example.is_file():
                    subprocess.run([str(tray_example), "--smoke-test"], cwd=binary.parent,
                                   env=environment, check=True, timeout=15)
            finally:
                hidden.rename(build_dir)
        finally:
            shutil.move(str(moved), prefix)
            (prefix / "examples" / executable).unlink(missing_ok=True)
    print("PASS: relocated install works without the build tree or library-path environment overrides")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--prefix", type=Path, required=True)
    parser.add_argument("--build-dir", type=Path, required=True)
    args = parser.parse_args()
    verify(args.prefix, args.build_dir)
