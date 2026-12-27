"""Local smoke tests on a supplied ZIP. No game data goes into the package."""
import os
from pathlib import Path
import struct
import subprocess
import zipfile

from PIL import Image
from hotd4_project import core, entry, out, project, start_movie

runner = Path(os.getenv("CHIMERA_RUN", r"H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)\bin\chimera-run.exe"))
game = Path(os.environ["HOTD_ZIP"])
files = [entry(game, "game")]
neutral = "|    0,    0,.......|"


def verify(name, boot, lines, mounts):
    path = project(mounts, boot, lines)
    dest = out / name
    dest.mkdir(exist_ok=True)
    subprocess.run([runner, "--project", path, core, "--files", game.parent, "--files", out,
                    "--gpu", "--frames", str(len(lines)), "--dump", "Boot=boot.bin",
                    "--screenshot", f"{len(lines)-1}=frame.tga", "--export-savedata", "nv"],
                   cwd=dest, check=True, timeout=600)
    data = (dest/"boot.bin").read_bytes()
    assert struct.unpack_from("<2I", data, 32) == (0, len(lines)), data[44:124]
    assert struct.unpack_from("<2I", data, 164) == (1280, 768)
    swaps = struct.unpack_from("<I", data, 312)[0]
    # Asset loading may use multiple bounded interpreter slices.
    assert swaps >= len(lines) * 9 // 10, swaps
    with Image.open(dest/"frame.tga") as im:
        assert im.size == (1280, 768)
        assert im.convert("RGB").getbbox()
    print(name, "OK")
    return dest


lines = [neutral]*80
lines[15:18] = ["|    0,    0,..V....|"]*3
lines[35:38] = ["|    0,    0,...T...|"]*3
lines[56:] = ["|-8000, 2000,....G.N|"]*24
first = verify("hotd-input", "test", lines, files)
save = out/"hotd-input.zip"
with zipfile.ZipFile(save, "w") as z:
    for name, size in (("eeprom.bin",4352),("sram.bin",180224)):
        assert (first/"nv"/name).stat().st_size==size
        z.write(first/"nv"/name, name)
second = verify("hotd-reload", "test", lines, files+[entry(save,"savedata")])
for name in ("eeprom.bin", "sram.bin"):
    assert (first/"nv"/name).read_bytes() == (second/"nv"/name).read_bytes()
verify("hotd-boot", "normal", [neutral]*95, files)


# Opt-in longer route on a local GPU. Exercise the two coins, Start,
# a cutscene skip and analog input beyond the first stage load.
if os.getenv("HOTD_LONG"):
    lines = start_movie() + [neutral]*861
    for i in range(390,len(lines)):
        lines[i] = f"|{(i%50-25)*160:5d},{(i%80-40)*80:5d},....G..|"
    for frame in (490,550,630):
        lines[frame:frame+3] = ["|    0,    0,S......|"]*3
    verify("hotd-chapter1","normal",lines,files)
