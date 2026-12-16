"""Non-destructive preflight for a local Windows build."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

GAME = Path(__file__).resolve().parents[1]
ZONE = "Content/BrokenSky/Maps/L_Zone.umap"
DEV = "Content/BrokenSky/Maps/L_Dev.umap"


def check(engine, dev=False):
    faults = []
    descriptor = json.loads((GAME / "BrokenSky.uproject").read_text(encoding="utf-8-sig"))
    if not engine:
        faults.append("Set BROKEN_SKY_ENGINE to the folder containing Engine.")
    else:
        base = Path(engine) / "Engine"
        for name in ("Build/BatchFiles/Build.bat", "Build/BatchFiles/RunUAT.bat",
                     "Binaries/Win64/UnrealEditor.exe", "Build/Build.version"):
            if not (base / name).is_file():
                faults.append(f"Missing engine file {name}")
        version = base / "Build/Build.version"
        if version.is_file():
            info = json.loads(version.read_text(encoding="utf-8-sig"))
            if f"{info['MajorVersion']}.{info['MinorVersion']}" != descriptor["EngineAssociation"]:
                faults.append("The engine version differs from BrokenSky.uproject.")
    level = GAME / (DEV if dev else ZONE)
    if not level.is_file():
        faults.append(f"Restore game/{DEV} from Git LFS." if dev else
                      f"Download the matching level into game/{ZONE}.")
    else:
        with level.open("rb") as f:
            if f.read(4) != b"\xc1\x83\x2a\x9e":
                faults.append(f"{level.name} is not a Win64 Unreal package.")
    try:
        status = subprocess.check_output(["git", "lfs", "ls-files", "--name-only"], cwd=GAME.parent)
    except (OSError, subprocess.CalledProcessError):
        faults.append("Git LFS could not read this checkout.")
    else:
        missing = []
        names = [p for p in status.decode("utf8").splitlines() if p.startswith("game/")]
        if not names:
            faults.append("This checkout has no tracked game LFS files.")
        for path in names:
            try:
                with (GAME.parent / path).open("rb") as f:
                    if f.read(48).startswith(b"version https://git-lfs.") or f.tell() == 0:
                        missing.append(path)
            except OSError:
                missing.append(path)
        if missing:
            faults.append(f"Fetch Git LFS content for {len(missing)} game files including {missing[0]}.")
    for fault in faults:
        print(fault, file=sys.stderr)
    if not faults:
        print(f"Engine tools, {level.name} header and game LFS files found.")
    return int(bool(faults))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", default=os.getenv("BROKEN_SKY_ENGINE"))
    parser.add_argument("--dev", action="store_true", help="check the included test level for the smoke test")
    args = parser.parse_args()
    sys.exit(check(args.engine, args.dev))
