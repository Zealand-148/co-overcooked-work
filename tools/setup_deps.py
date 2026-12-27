#!/usr/bin/env python3
"""为 Android 和 Windows 工程准备 Cocos2d-x 源码、预编译库和 JSON 单头文件。

在线运行 python tools/setup_deps.py。离线时传入 --engine-zip X.zip --deps-zip Y.zip。

第三方依赖放在 third_party/，与自研 Classes/ 分离。CMake 和 Gradle 通过同一个
cocos2d-x 目录分别找到原生引擎和 Java 模块，预编译库放在它的 external/ 子目录。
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
    # 版本号来自引擎的 external/config.json。更换引擎时两处版本必须一起核对。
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
    """联合检查大小、ZIP 目录和条目数，过滤截断的下载文件及错误页面。"""
    if not path.exists() or path.stat(
    ).st_size <= minimum_bytes or not zipfile.is_zipfile(path):
        return False
    try:
        with zipfile.ZipFile(path) as archive:
            return len(archive.namelist()) >= MIN_ZIP_ENTRIES
    except (zipfile.BadZipFile, OSError):
        return False


def fetch_archive(urls: list[str], target: Path, minimum_bytes: int) -> None:
    """优先复用下载缓存。失败时清理残留文件，再尝试下一个地址。"""
    if is_valid_zip(target, minimum_bytes):
        print(
            f"[skip] {target.name} already downloaded ({target.stat().st_size} bytes)"
        )
        return
    for url in urls:
        try:
            print(f"[get ] {url}")
            with urllib.request.urlopen(
                    url, timeout=90) as source, target.open("wb") as sink:
                shutil.copyfileobj(source, sink, 1024 * 256)
            if is_valid_zip(target, minimum_bytes):
                print(f"[ok  ] {target.name}: {target.stat().st_size} bytes")
                return
            print(
                f"[warn] incomplete archive ({target.stat().st_size} bytes), trying next mirror"
            )
        except Exception as error:  # noqa: BLE001 - try the next mirror
            print(f"[warn] {type(error).__name__}: {error}")
        target.unlink(missing_ok=True)
    raise RuntimeError(
        f"Could not download a valid {target.name}; use --engine-zip/--deps-zip"
    )


def fetch_text(urls: list[str], target: Path) -> None:
    """仓库通常已经带有 json.hpp，只有文件缺失时才从指定版本补齐。"""
    if target.exists() and target.stat().st_size > 100_000:
        print(f"[skip] {target.name} already present")
        return
    for url in urls:
        try:
            print(f"[get ] {url}")
            with urllib.request.urlopen(
                    url, timeout=60) as source, target.open("wb") as sink:
                shutil.copyfileobj(source, sink)
            if target.stat().st_size > 100_000:
                return
        except Exception as error:  # noqa: BLE001
            print(f"[warn] {type(error).__name__}: {error}")
        target.unlink(missing_ok=True)
    raise RuntimeError(f"Could not download {target.name}")


def extract(zip_path: Path, destination: Path) -> Path:
    """GitHub 发布包包含一层带版本号的根目录，将它交给调用方统一重命名。"""
    if not zipfile.is_zipfile(zip_path):
        raise RuntimeError(
            f"{zip_path} is not a valid ZIP archive; delete it and retry")
    destination.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(zip_path) as archive:
        members = [Path(entry) for entry in archive.namelist()]
        if not members or any(
                p.anchor or not p.parts or ".." in p.parts for p in members):
            raise RuntimeError(f"{zip_path} contains invalid archive paths")
        root = members[0].parts[0]
        if any(p.parts[0] != root for p in members):
            raise RuntimeError(
                f"{zip_path} must contain a single root directory")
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
    # 缓存只保存可重复使用的压缩包，临时展开目录在安装结束或异常退出时自动清理。
    cache = Path(tempfile.gettempdir()) / "stovesquad-deps"
    cache.mkdir(exist_ok=True)

    engine_zip = args.engine_zip or cache / "cocos2d-x-4.0.zip"
    deps_zip = args.deps_zip or cache / "metal-support-22.zip"
    if not args.engine_zip:
        fetch_archive(ENGINE_URLS, engine_zip, MIN_ENGINE_BYTES)
    if not args.deps_zip:
        fetch_archive(DEPS_URLS, deps_zip, MIN_DEPS_BYTES)

    # 先在临时目录校验两份包。即便离线压缩包损坏，也不应提前清空现有引擎。
    engine_target = third_party / "cocos2d-x"
    with tempfile.TemporaryDirectory(dir=cache) as staging:
        unpacked_engine = extract(engine_zip, Path(staging) / "src")
        unpacked_deps = extract(deps_zip, Path(staging) / "lib")
        if not (unpacked_engine / "cocos" / "cocos2d.h").is_file():
            raise RuntimeError("engine archive did not contain cocos/cocos2d.h")
        if not (unpacked_deps / "CMakeLists.txt").is_file():
            raise RuntimeError(
                "prebuilt dependency archive is missing external/CMakeLists.txt"
            )
        # 离线用户也可以按目标平台单独准备依赖。至少要有一个受支持平台的预编译库。
        png = unpacked_deps / "png/prebuilt"
        if not any(
            (png / lib).is_file()
                for lib in ("android/arm64-v8a/libpng.a", "win32/libpng.lib")):
            raise RuntimeError(
                "prebuilt archive is missing both Android arm64 and Win32 libpng"
            )

        # 保留引擎自己的版本配置。库内的 Android、Windows 等平台子目录由 CMake 选择。
        shutil.copytree(unpacked_deps,
                        unpacked_engine / "external",
                        dirs_exist_ok=True,
                        ignore=shutil.ignore_patterns("config.json"))
        if engine_target.exists():
            shutil.rmtree(engine_target)
        shutil.move(str(unpacked_engine), str(engine_target))

    json_header = third_party / "json.hpp"
    if not json_header.exists():
        fetch_text(JSON_URLS, json_header)
    print(
        "[done] dependencies are ready; see README.md for the Gradle build steps"
    )
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as error:  # noqa: BLE001 - setup script reports the root cause
        print(f"[fail] {error}", file=sys.stderr)
        sys.exit(1)
