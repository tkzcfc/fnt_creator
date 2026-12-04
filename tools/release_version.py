"""Plan a release without changing the repository or reserving a tag."""

import argparse
import json
import os
import re
import subprocess
from pathlib import Path

from build_matrix import make_matrix

VERSION_PATTERN = r"(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)"


def parse_version(value):
    if not re.fullmatch(VERSION_PATTERN, value):
        raise ValueError(f"Invalid version: {value!r}; expected MAJOR.MINOR.PATCH")
    return tuple(map(int, value.split(".")))


def next_version(current, tags, bump):
    versions = [parse_version(current)]
    for tag in tags:
        if re.fullmatch("v" + VERSION_PATTERN, tag):
            versions.append(parse_version(tag[1:]))
    version = list(max(versions))
    index = {"major": 0, "minor": 1, "patch": 2}[bump]
    version[index] += 1
    for i in range(index + 1, 3):
        version[i] = 0
    return ".".join(map(str, version))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bump", choices=("patch", "minor", "major"), default="patch")
    args = parser.parse_args()
    if os.environ.get("GITHUB_REF_TYPE") != "branch":
        parser.error("Releases must be dispatched from a branch, not a tag.")
    selected = [target for target in (
        "windows-x64", "windows-arm64", "macos-x64", "macos-arm64", "linux-x64", "linux-arm64"
    ) if os.environ.get("RELEASE_" + target.upper().replace("-", "_")) == "true"]
    if not selected:
        parser.error("Select at least one release target.")
    tags = subprocess.check_output(["git", "tag", "--list"], text=True).splitlines()
    version = next_version(Path("VERSION").read_text().strip(), tags, args.bump)
    sha = subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip()
    outputs = {
        "version": version,
        "tag": "v" + version,
        "source_sha": sha,
        "matrix": json.dumps(make_matrix("custom", ",".join(selected)), separators=(",", ":")),
    }
    with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
        for key, value in outputs.items():
            print(f"{key}={value}", file=output)
    print(json.dumps(outputs, indent=2))


if __name__ == "__main__":
    main()
