"""Publish only verified assets, with an atomic branch/version-tag update."""

import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import zipfile

from release_version import parse_version


def git(*args):
    return subprocess.check_output(["git", *args], text=True).strip()


def verify_assets(directory, version, matrix, source_sha):
    parse_version(version)
    expected = {f"fnt_creator-v{version}-{target['name']}.zip": target["name"]
                for target in matrix["include"]}
    archives = {path.name: path for path in directory.glob("*.zip")}
    if not expected or archives.keys() != expected.keys():
        raise ValueError(f"Release assets do not match selected targets: expected {sorted(expected)}, got {sorted(archives)}")
    checksums = []
    for name, target in sorted(expected.items()):
        path = archives[name]
        root = path.stem + "/"
        with zipfile.ZipFile(path) as zipped:
            if zipped.testzip() is not None:
                raise ValueError(f"Corrupt ZIP: {name}")
            info = json.loads(zipped.read(root + "BUILD-INFO.json"))
            if info != {"version": version, "tag": "v" + version, "target": target,
                        "source_commit": source_sha}:
                raise ValueError(f"Unexpected build metadata in {name}")
            if zipped.read(root + "VERSION").decode().strip() != version:
                raise ValueError(f"Unexpected VERSION in {name}")
            executable = "fnt_creator.exe" if target.startswith("windows-") else "fnt_creator"
            for required in (executable, "locales/es.json", "resources/presets/example.json",
                             "example/config.json", "example/montserrat_bold.ttf",
                             "example/OFL.txt", "START-HERE.txt"):
                if not zipped.getinfo(root + required).file_size:
                    raise ValueError(f"Empty required asset: {required}")
        with path.open('rb') as stream:
            digest = hashlib.file_digest(stream, 'sha256').hexdigest()
        checksums.append(f"{digest}  {name}\n")
    checksum_path = directory / "SHA256SUMS"
    checksum_path.write_text("".join(checksums), encoding="utf-8")
    return [archives[name] for name in sorted(archives)] + [checksum_path]


def commit_version_and_tag(version, source_sha, branch, run_id):
    tag = "v" + version
    marker = f"FNT Creator {tag}\n\nWorkflow run: {run_id}\nSource commit: {source_sha}"
    existing = git("tag", "--list", tag)
    if existing:
        # A rerun may resume a draft after this run already pushed its commit/tag.
        if (git("for-each-ref", "--format=%(contents)", "refs/tags/" + tag) != marker
                or git("rev-parse", tag + "^{}^") != source_sha
                or git("diff-tree", "--no-commit-id", "--name-only", "-r", tag + "^{}") != "VERSION"
                or git("show", tag + ":VERSION") != version):
            raise ValueError(f"Tag {tag} already exists and does not belong to this workflow run")
        return tag
    remote = git("ls-remote", "origin", "refs/heads/" + branch).split()
    if not remote or remote[0] != source_sha:
        raise ValueError("Source branch changed during the build. Run a new release from its latest commit.")
    if git("rev-parse", "HEAD") != source_sha or git("status", "--porcelain", "--untracked-files=no"):
        raise ValueError("Publish checkout must have the original, clean source commit")
    Path("VERSION").write_text(version + "\n", encoding="utf-8")
    git("add", "VERSION")
    identity = ("-c", "user.name=github-actions[bot]", "-c",
                "user.email=41898282+github-actions[bot]@users.noreply.github.com")
    git(*identity, "commit", "-m", f"chore: release {tag}")
    git(*identity, "tag", "-a", tag, "-m", marker)
    # The branch and tag either both move or neither moves; no force pushes.
    git("push", "--atomic", "origin", f"HEAD:refs/heads/{branch}", "refs/tags/" + tag)
    return tag


def main():
    version = os.environ["RELEASE_VERSION"]
    source_sha = os.environ["RELEASE_SOURCE_SHA"]
    matrix = json.loads(os.environ["RELEASE_MATRIX"])
    assets = verify_assets(Path("release-assets"), version, matrix, source_sha)
    tag = commit_version_and_tag(version, source_sha, os.environ["GITHUB_REF_NAME"], os.environ["GITHUB_RUN_ID"])
    # List authenticated releases to distinguish a missing release from an API error.
    releases = json.loads(subprocess.check_output([
        "gh", "api", "--paginate", "--slurp", f"repos/{os.environ['GITHUB_REPOSITORY']}/releases"
    ], text=True))
    release = next((item for page in releases for item in page if item["tag_name"] == tag), None)
    if release is not None and not release["draft"]:
        actual = {item["name"]: item["size"] for item in release["assets"]}
        expected = {path.name: path.stat().st_size for path in assets}
        if actual != expected:
            raise ValueError("Published release assets differ; existing public assets will not be overwritten")
        with tempfile.TemporaryDirectory(prefix="fnt-checksums-") as temp:
            subprocess.run(["gh", "release", "download", tag, "--pattern", "SHA256SUMS", "--dir", temp], check=True)
            if (Path(temp) / "SHA256SUMS").read_bytes() != (Path("release-assets") / "SHA256SUMS").read_bytes():
                raise ValueError("Published checksums differ; public assets will not be overwritten")
        print(f"Release {tag} was already published by this run")
        return
    if release is None:
        subprocess.run(["gh", "release", "create", tag, "--verify-tag", "--draft",
                        "--title", f"FNT Creator {tag}", "--generate-notes"], check=True)
    subprocess.run(["gh", "release", "upload", tag, *(str(path) for path in assets), "--clobber"], check=True)
    subprocess.run(["gh", "release", "edit", tag, "--draft=false", "--latest"], check=True)
    print(f"Published {tag} with {len(assets) - 1} platform ZIP(s) and SHA256SUMS")


if __name__ == "__main__":
    main()
