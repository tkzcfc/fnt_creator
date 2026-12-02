"""Select GitHub Actions build targets from system or architecture names."""

import argparse
import json
import sys


TARGETS = (
    {"name": "linux-x64", "os": "ubuntu-latest"},
    {"name": "linux-arm64", "os": "ubuntu-24.04-arm"},
    {
        "name": "macos-arm64",
        "os": "macos-latest",
        "cmake_args": "-DCMAKE_OSX_ARCHITECTURES=arm64",
    },
    {
        "name": "macos-x64",
        "os": "macos-latest",
        "cmake_args": "-DCMAKE_OSX_ARCHITECTURES=x86_64",
        "cross": True,
    },
    {"name": "windows-x64", "os": "windows-latest", "cmake_args": "-A x64"},
    {
        "name": "windows-arm64",
        "os": "windows-latest",
        "cmake_args": "-A ARM64",
        "cross": True,
    },
)
SYSTEMS = ("linux", "macos", "windows")
PLATFORMS = ("all", *SYSTEMS, "custom")


def make_matrix(platform="all", targets=""):
    if platform not in PLATFORMS:
        raise ValueError(f"Unknown platform: {platform}")
    if platform == "custom":
        selections = [part.strip().lower() for part in targets.split(",")]
        if not all(selections):
            raise ValueError("Custom targets must be a non-empty comma-separated list.")
    else:
        selections = [platform]

    supported = {"all", *SYSTEMS, *(target["name"] for target in TARGETS)}
    unknown = sorted(set(selections) - supported)
    if unknown:
        raise ValueError(
            "Unknown targets: " + ", ".join(unknown)
            + ". Supported values: " + ", ".join(sorted(supported))
        )

    selected = [
        dict(target) for target in TARGETS
        if "all" in selections
        or target["name"] in selections
        or target["name"].split("-", 1)[0] in selections
    ]
    return {"include": selected}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--platform", choices=PLATFORMS, default="all")
    parser.add_argument("--targets", default="")
    args = parser.parse_args()
    try:
        matrix = make_matrix(args.platform, args.targets)
    except ValueError as error:
        parser.error(str(error))
    json.dump(matrix, sys.stdout, separators=(",", ":"))
    print()


if __name__ == "__main__":
    main()
