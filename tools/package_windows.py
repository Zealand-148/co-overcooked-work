"""Package a tested interactive CMake build without saves, debug tools or stale assets."""
import argparse
import hashlib
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="CMake build directory")
    parser.add_argument("--crt",
                        type=Path,
                        required=True,
                        help="x86 Microsoft.VC*.CRT redist directory")
    parser.add_argument("--output",
                        type=Path,
                        required=True,
                        help="destination .zip file")
    args = parser.parse_args()
    config = (args.build /
              "CMakeCache.txt").read_text(encoding="utf-8").splitlines()
    if "STOVE_SCENE_TESTS:BOOL=OFF" not in config or "CMAKE_BUILD_TYPE:STRING=Release" not in config:
        parser.error(
            "requires an interactive Release build (Ninja, STOVE_SCENE_TESTS=OFF)"
        )
    binary = args.build / "bin/StoveSquad"
    if not all((args.crt / name).is_file()
               for name in ("msvcp140.dll", "vcruntime140.dll")):
        parser.error("missing VC runtime")
    files = {"Windows/StoveSquad.exe": binary / "StoveSquad.exe"}
    for folder in (binary, args.crt):
        for dll in sorted(folder.glob("*.dll")):
            files["Windows/" + dll.name] = dll
    for name, path in files.items():
        data = path.read_bytes()
        offset = int.from_bytes(data[60:64], "little")
        if data[offset:offset + 6] != b"PE\x00\x00\x4c\x01":
            parser.error(f"{name} must be x86")
    for asset in ("pixelchef.png", "devices.png", "dishes.png", "siping.png",
                  "jiading.png", "canteen.png", "spring-floor.png",
                  "autumn-floor.png", "README.txt"):
        files["Windows/Resources/" + asset] = ROOT / "Resources" / asset
    for source, prefix, glob in [("Resources/audio", "Windows/Resources/audio",
                                  "*.ogg"), ("licenses", "licenses", "*.txt")]:
        for path in sorted((ROOT / source).glob(glob)):
            files[prefix + "/" + path.name] = path
    for doc in ("音频素材来源.md", "Windows试玩指南.txt"):
        files["ReadMe.txt" if doc.endswith(".txt") else "docs/" +
              doc] = ROOT / "docs" / doc
    # 房主第一次建房可能被 Windows 防火墙拦截；交付包附带可右键管理员运行的放行脚本。
    files["Windows/允许局域网联机.bat"] = ROOT / "tools" / "允许局域网联机.bat"
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with ZipFile(args.output, "x", compression=ZIP_DEFLATED,
                 compresslevel=9) as archive:
        for name, path in files.items():
            archive.write(path, name)
    with ZipFile(args.output) as archive:
        if archive.testzip() is not None:
            raise RuntimeError("ZIP integrity check failed")
    digest = hashlib.sha256(args.output.read_bytes()).hexdigest()
    args.output.with_suffix(".zip.sha256").write_text(
        f"{digest}  {args.output.name}\n", encoding="ascii")
    print(args.output.name, len(files), digest)


if __name__ == "__main__":
    main()
