#!/usr/bin/env python3
"""Prepare the third-party dependencies for the StoveSquad Android build.

Usage:
    python tools/setup_deps.py                     # download from upstream
    python tools/setup_deps.py --engine-zip X.zip --deps-zip Y.zip
                                                   # fully offline/local zips

Result:
    third_party/cocos2d-x/            cocos2d-x 4.0 engine sources
    third_party/cocos2d-x/external/   engine prebuilt third-party libraries
    third_party/json.hpp              nlohmann/json single header (vendored)

The engine and its binary dependencies are deliberately NOT committed: they
live in their own directory, separate from the team-written Classes/ sources.
"""

import argparse
import shutil
import sys
import tempfile
import urllib.request
import zipfile
from pathlib import Path

ENGINE_URLS = [
    "https://codeload.github.com/cocos2d/cocos2d-x/zip/refs/tags/cocos2d-x-4.0",
    "https://gh-proxy.com/https://github.com/cocos2d/cocos2d-x/archive/refs/tags/cocos2d-x-4.0.zip",
]
DEPS_URLS = [
    # Official codeload can be very slow for this 100+ MB archive; a mirror is used
    # as a fallback so the reproducible build does not silently stall.
    "https://codeload.github.com/cocos2d/cocos2d-x-3rd-party-libs-bin/zip/refs/tags/metal-support-22",
    "https://gh-proxy.com/https://github.com/cocos2d/cocos2d-x-3rd-party-libs-bin/archive/refs/tags/metal-support-22.zip",
]
JSON_URLS = [
    "https://raw.githubusercontent.com/nlohmann/json/v3.11.3/single_include/nlohmann/json.hpp",
]
MIN_DEPS_BYTES = 40 * 1024 * 1024
MIN_ENGINE_BYTES = 2 * 1024 * 1024
MIN_ZIP_ENTRIES = 1000


def is_valid_zip(path: Path, minimum_bytes: int) -> bool:
    """A truncated archive can still satisfy is_zipfile(); require enough members."""
    if not path.exists() or path.stat().st_size <= minimum_bytes or not zipfile.is_zipfile(path):
        return False
    try:
        with zipfile.ZipFile(path) as archive:
            return len(archive.namelist()) >= MIN_ZIP_ENTRIES
    except (zipfile.BadZipFile, OSError):
        return False


def fetch_archive(urls: list[str], target: Path, minimum_bytes: int) -> None:
    """Try each mirror in order; keep only a complete, valid ZIP archive."""
    if is_valid_zip(target, minimum_bytes):
        print(f"[skip] {target.name} already downloaded ({target.stat().st_size} bytes)")
        return
    for url in urls:
        try:
            print(f"[get ] {url}")
            with urllib.request.urlopen(url, timeout=90) as source, target.open("wb") as sink:
                shutil.copyfileobj(source, sink, 1024 * 256)
            if is_valid_zip(target, minimum_bytes):
                print(f"[ok  ] {target.name}: {target.stat().st_size} bytes")
                return
            print(f"[warn] incomplete archive ({target.stat().st_size} bytes), trying next mirror")
        except Exception as error:  # noqa: BLE001 - try the next mirror
            print(f"[warn] {type(error).__name__}: {error}")
        target.unlink(missing_ok=True)
    raise RuntimeError(f"Could not download a valid {target.name}; use --engine-zip/--deps-zip")


def fetch_text(urls: list[str], target: Path) -> None:
    if target.exists() and target.stat().st_size > 100_000:
        print(f"[skip] {target.name} already present")
        return
    for url in urls:
        try:
            print(f"[get ] {url}")
            with urllib.request.urlopen(url, timeout=60) as source, target.open("wb") as sink:
                shutil.copyfileobj(source, sink)
            if target.stat().st_size > 100_000:
                return
        except Exception as error:  # noqa: BLE001
            print(f"[warn] {type(error).__name__}: {error}")
        target.unlink(missing_ok=True)
    raise RuntimeError(f"Could not download {target.name}")


def extract(zip_path: Path, destination: Path) -> Path:
    if not zipfile.is_zipfile(zip_path):
        raise RuntimeError(f"{zip_path} is not a valid ZIP archive; delete it and retry")
    destination.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(zip_path) as archive:
        root = Path(archive.namelist()[0]).parts[0]
        archive.extractall(destination)
    return destination / root


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--engine-zip", type=Path)
    parser.add_argument("--deps-zip", type=Path)
    args = parser.parse_args()

    project = Path(__file__).resolve().parent.parent
    third_party = project / "third_party"
    third_party.mkdir(exist_ok=True)
    cache = Path(tempfile.gettempdir()) / "stovesquad-deps"
    cache.mkdir(exist_ok=True)

    engine_zip = args.engine_zip or cache / "cocos2d-x-4.0.zip"
    deps_zip = args.deps_zip or cache / "metal-support-22.zip"
    if not args.engine_zip:
        fetch_archive(ENGINE_URLS, engine_zip, MIN_ENGINE_BYTES)
    if not args.deps_zip:
        fetch_archive(DEPS_URLS, deps_zip, MIN_DEPS_BYTES)

    engine_target = third_party / "cocos2d-x"
    if engine_target.exists():
        shutil.rmtree(engine_target)
    unpacked_engine = extract(engine_zip, cache / "engine-unpacked")
    shutil.move(str(unpacked_engine), str(engine_target))
    if not (engine_target / "cocos" / "cocos2d.h").exists():
        raise RuntimeError("engine archive did not contain cocos/cocos2d.h")

    unpacked_deps = extract(deps_zip, cache / "deps-unpacked")
    external = engine_target / "external"
    external.mkdir(exist_ok=True)
    for item in unpacked_deps.iterdir():
        destination = external / item.name
        if item.is_dir():
            if destination.exists():
                shutil.rmtree(destination)
            shutil.copytree(item, destination)
        elif item.name != "config.json":
            shutil.copy2(item, destination)
    if not (external / "CMakeLists.txt").exists():
        raise RuntimeError("prebuilt dependency archive is missing external/CMakeLists.txt")

    json_header = third_party / "json.hpp"
    if not json_header.exists():
        fetch_text(JSON_URLS, json_header)
    print("[done] dependencies are ready; see README.md for the Gradle build steps")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as error:  # noqa: BLE001 - setup script reports the root cause
        print(f"[fail] {error}", file=sys.stderr)
        sys.exit(1)
