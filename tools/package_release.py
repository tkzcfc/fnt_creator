"""Create a complete portable ZIP; never copy arbitrary build/user files."""

import argparse
import json
import shutil
import stat
import subprocess
import tempfile
import zipfile
from pathlib import Path

from build_matrix import TARGETS
from release_version import parse_version

ROOT = Path(__file__).resolve().parents[1]


def package(binary_dir, output_dir, version, target, source_sha, skia_dir):
    parse_version(version)
    if target not in {item["name"] for item in TARGETS}:
        raise ValueError(f"Unsupported target: {target}")
    name = f"fnt_creator-v{version}-{target}"
    executable = "fnt_creator.exe" if target.startswith("windows-") else "fnt_creator"
    for required in (binary_dir / executable, binary_dir / "locales/es.json",
                     binary_dir / "resources/presets/example.json"):
        if not required.is_file():
            raise FileNotFoundError(f"Missing package input: {required}")
    output_dir.mkdir(parents=True, exist_ok=True)
    archive = output_dir / (name + ".zip")
    with tempfile.TemporaryDirectory(prefix="fnt-package-") as temp:
        stage = Path(temp) / name
        stage.mkdir()
        shutil.copy2(binary_dir / executable, stage / executable)
        if not target.startswith("windows-"):
            (stage / executable).chmod(0o755)
        # All libraries in this build are static except OS-provided libraries.
        # Preserve any explicitly staged runtime libraries, but exclude static libs/tests.
        for pattern in ("*.dll", "*.dylib", "*.so", "*.so.*"):
            for library in binary_dir.glob(pattern):
                shutil.copy2(library, stage / library.name)
        for directory in ("locales", "resources/presets"):
            shutil.copytree(binary_dir / directory, stage / directory)
        # Explicit project inputs avoid including user exports and smoke-test output.
        tracked = subprocess.check_output(
            ["git", "ls-files", "-z", "--", "example", "imgs"], cwd=ROOT
        ).decode("utf-8").split("\0")
        for relative in filter(None, tracked):
            source = ROOT / relative
            dest = stage / relative
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, dest)
        # This notice is also included when testing before the new file is committed.
        shutil.copy2(ROOT / "example/OFL.txt", stage / "example/OFL.txt")
        for filename in ("readme.md", "readme.en.md"):
            shutil.copy2(ROOT / filename, stage / filename)
        shutil.copy2(ROOT / "docs/portable-readme.txt", stage / "START-HERE.txt")
        shutil.copytree(ROOT / "docs/licenses", stage / "licenses")
        # skia-pack also ships notices for a number of its bundled dependencies.
        for source in skia_dir.rglob("*"):
            if source.is_file() and source.name.upper().startswith(("LICENSE", "COPYING", "NOTICE")):
                dest = stage / "licenses/skia-pack" / source.relative_to(skia_dir)
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(source, dest)
        for source, dest in (
            ("3rd/glfw/LICENSE.md", "glfw.txt"),
            ("3rd/imgui/LICENSE.txt", "imgui.txt"),
            ("3rd/asyncplusplus/LICENSE", "asyncplusplus.txt"),
        ):
            shutil.copy2(ROOT / source, stage / "licenses" / dest)
        # Embedded notices are the authoritative notices for these vendored versions.
        for source, dest, start, end in (
            ("3rd/glm/glm.hpp", "glm.txt", "/// Copyright", "/// @ref core"),
            ("apps/fnt_creator/tinyutf8.h", "tinyutf8.txt", "/*", "*/"),
            ("apps/fnt_creator/ajson.hpp", "ajson-notice.txt", "/*", "*/"),
            ("3rd/stb/stb_image.h", "stb-image.txt", "ALTERNATIVE A", None),
            ("3rd/stb/stb_image_write.h", "stb-image-write.txt", "ALTERNATIVE A", None),
        ):
            text = (ROOT / source).read_text(encoding="utf-8-sig")
            text = text[text.index(start):]
            if end:
                text = text[:text.index(end)]
            (stage / "licenses" / dest).write_text(text, encoding="utf-8")
        (stage / "VERSION").write_text(version + "\n", encoding="utf-8")
        (stage / "BUILD-INFO.json").write_text(json.dumps({
            "version": version, "tag": "v" + version, "target": target,
            "source_commit": source_sha,
        }, indent=2) + "\n", encoding="utf-8")
        # Store Unix executable permissions explicitly, even when packaging on Windows.
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as zipped:
            for source in sorted(stage.rglob("*")):
                if source.is_file():
                    entry = zipfile.ZipInfo.from_file(source, str(source.relative_to(stage.parent)))
                    entry.create_system = 3
                    mode = 0o755 if source == stage / executable and not target.startswith("windows-") else 0o644
                    entry.external_attr = (stat.S_IFREG | mode) << 16
                    entry.compress_type = zipfile.ZIP_DEFLATED
                    zipped.writestr(entry, source.read_bytes())
    return archive


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary-dir", type=Path, required=True)
    parser.add_argument("--output-dir", type=Path, default=Path("dist"))
    parser.add_argument("--version", required=True)
    parser.add_argument("--target", required=True)
    parser.add_argument("--source-sha", required=True)
    parser.add_argument("--skia-dir", type=Path, default=Path("build/_deps/skia_pack-src"))
    args = parser.parse_args()
    if not args.skia_dir.is_dir():
        parser.error("Skia package directory is missing (required to collect bundled notices).")
    print(package(args.binary_dir, args.output_dir, args.version, args.target, args.source_sha, args.skia_dir))


if __name__ == "__main__":
    main()
