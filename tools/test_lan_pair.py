"""Windows Cocos two-process test. Requires a LAN adapter and TCP 47077 free."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build",
                        type=Path,
                        help="CMake build with STOVE_SCENE_TESTS=ON")
    args = parser.parse_args()
    build = args.build.resolve()
    if "STOVE_SCENE_TESTS:BOOL=ON" not in (
            build / "CMakeCache.txt").read_text("utf-8").splitlines():
        parser.error("requires -DSTOVE_SCENE_TESTS=ON")
    binary = build / "bin/StoveSquad"
    report = build / "lan-pair"
    report.mkdir(exist_ok=True)
    # 两个进程必须有独立的 Save，不能读写玩家实际存档和重连令牌。
    with tempfile.TemporaryDirectory(dir=build) as work:
        processes = {}
        folders = {name: Path(work, name) for name in ("host", "guest")}
        for folder in folders.values():
            folder.mkdir()
            for file in [binary / "StoveSquad.exe", *binary.glob("*.dll")]:
                shutil.copyfile(file, folder / file.name)
            shutil.copytree(binary / "Resources", folder / "Resources")

        def launch(role):
            folder = folders[role]
            processes[role] = subprocess.Popen([str(folder / "StoveSquad.exe")],
                                               cwd=folder,
                                               env=dict(os.environ,
                                                        STOVE_TEST_PAIR=role))

        def log(role):
            path = folders[role] / "Save/scenes.log"
            return path.read_text("utf-8") if path.is_file() else ""

        try:
            launch("host")
            deadline = time.monotonic() + 20
            while "PASS host lobby" not in log("host"):
                if processes["host"].poll() is not None or time.monotonic(
                ) > deadline:
                    raise RuntimeError(
                        "Host did not start. Check the LAN adapter and TCP 47077."
                    )
                time.sleep(0.1)
            launch("guest")
            deadline = time.monotonic() + 100
            for proc in processes.values():
                proc.wait(timeout=max(1, deadline - time.monotonic()))
            if any(p.returncode != 0 for p in processes.values()):
                raise RuntimeError("Pair test failed. See the lan-pair logs.")
        finally:
            for role, proc in processes.items():
                if proc.poll() is None:
                    proc.terminate()
                    proc.wait(timeout=10)
                contents = log(role)
                print(role, contents, sep="\n")
                (report / f"{role}.txt").write_text(contents, encoding="utf-8")
                for image in (folders[role] / "Save").glob("*.png"):
                    shutil.copyfile(
                        image,
                        report / f"{role}.png" if image.name.startswith("pair-")
                        else report / f"{role}-failure.png")


if __name__ == "__main__":
    main()
