"""Compare two packages serially, using the same native Chimera inputs."""
import os
from pathlib import Path
import struct
import subprocess
import sys
import time

from hotd4_project import core, entry, out, project, start_movie

checkpoints = (440, 820, 960, 1100, 1200)


def compare(before, after):
    for suffix in [".bin", *(f"{i}.tga" for i in checkpoints)]:
        a, b = (Path(str(p) + suffix).read_bytes() for p in (before, after))
        if a != b:
            raise ValueError(f"Replay mismatch at {suffix}")
    for prefix in (before, after):
        data = Path(str(prefix) + ".bin").read_bytes()
        if struct.unpack_from("<II", data, 32) != (0, 1210):
            raise ValueError(f"Incomplete Chapter 1 run for {prefix}")
        stamps = [Path(f"{prefix}{i}.tga").stat().st_mtime_ns for i in checkpoints]
        for i in (2, 3):
            seconds = (stamps[-1] - stamps[i]) / 1e9
            print(prefix.name, checkpoints[i], "to", checkpoints[-1],
                  f"{seconds:.2f}s, {(checkpoints[-1]-checkpoints[i])/seconds:.2f} fps")


if __name__ == "__main__":
    runner = Path(os.environ["CHIMERA_RUN"]).resolve(strict=True)
    game = Path(os.environ["HOTD_ZIP"]).resolve(strict=True)
    files = [entry(game, "game")]
    lines = start_movie() + ["|    0,    0,.......|"] * 840
    for i in range(390, len(lines)):
        lines[i] = f"|{(i%50-25)*160:5d},{(i%80-40)*80:5d},....G..|"
    for frame in (420, 450, 490, 530, 570, 610, 840, 940, 1020):
        lines[frame:frame+3] = ["|    0,    0,S......|"] * 3
    dest = out / f"bench-{time.time_ns()}"
    dest.mkdir()
    for tag, pkg in (("before", Path(sys.argv[1]).resolve(strict=True)), ("after", core)):
        movie = project(files, "normal", lines, package=pkg)
        cmd = [runner, "--project", movie, pkg, "--files", game.parent, "--gpu",
               "--frames", str(len(lines)), "--dump", f"Boot={tag}.bin"]
        for i in checkpoints:
            cmd.extend(["--screenshot", f"{i}={tag}{i}.tga"])
        start = time.monotonic()
        subprocess.run(cmd, cwd=dest, check=True, timeout=1800)
        print(tag, f"{time.monotonic()-start:.2f}s")
    compare(dest / "before", dest / "after")
