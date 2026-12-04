"""Run the delivered executable and example from an extracted release archive."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import zipfile


def smoke(archive, version):
    with tempfile.TemporaryDirectory(prefix="fnt-smoke-") as temp:
        with zipfile.ZipFile(archive) as zipped:
            zipped.extractall(temp)
        roots = list(Path(temp).iterdir())
        if len(roots) != 1:
            raise ValueError("Expected one root directory in the portable ZIP")
        root = roots[0]
        executable = root / ("fnt_creator.exe" if os.name == "nt" else "fnt_creator")
        if os.name != "nt":
            executable.chmod(0o755)
        actual = subprocess.check_output([str(executable), "--version"], text=True).strip()
        if actual != f"FNT Creator {version}":
            raise ValueError(f"Packaged executable version mismatch: {actual!r}")
        # Run outside the source/build tree so missing runtime resources are visible.
        subprocess.run([str(executable), "config.json"], cwd=root / "example", check=True)
        for name in ("out.fnt", "out.png"):
            if (root / "example" / name).stat().st_size == 0:
                raise ValueError(f"Empty smoke-test output: {name}")
        print(f"Portable package OK: {archive}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, required=True)
    parser.add_argument("--version", required=True)
    args = parser.parse_args()
    smoke(args.archive, args.version)
