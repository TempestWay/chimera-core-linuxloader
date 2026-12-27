"""Exercise Ghost Squad Evolution with the original ZIP, Chimera Input Test and Save Data."""
import os
import struct
import subprocess
import zipfile
from pathlib import Path

from PIL import Image
from hotd4_project import core, entry, out, project

runner = Path(os.getenv("CHIMERA_RUN", r"H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)\bin\chimera-run.exe"))
game = Path(os.environ["GHOST_ZIP"])
with zipfile.ZipFile(game) as z:
    assert z.getinfo("vsg_l/vsg").CRC == 0xAA19F0C1
files = [entry(game, "game")]
neutral = "|    0,    0,........|"


def run(label, mode, lines, mounts, *extra):
    dest = out / ("ghost-" + label)
    dest.mkdir(exist_ok=True)
    path = project(mounts, mode, lines, system="GSEVO")
    subprocess.run([runner, "--project", path, core, "--files", game.parent, "--files", out,
                    "--gpu", "--frames", str(len(lines)), "--dump", "Boot=boot.bin",
                    "--screenshot", f"{len(lines)-1}=frame.tga", "--export-savedata", "nv", *extra],
                   cwd=dest, check=True, timeout=1800)
    boot = (dest/"boot.bin").read_bytes()
    assert struct.unpack_from("<2I", boot, 32) == (0, len(lines)), boot[44:124]
    assert struct.unpack_from("<I", boot, 312)[0] >= len(lines)*9//10
    with Image.open(dest/"frame.tga") as im:
        assert im.size == (640, 480) and im.convert("RGB").getbbox()
    print(label, "OK")
    return dest


lines = [neutral]*130
lines[29:31] = ["|    0,    0,..V.....|"]*2
lines[55:57] = ["|    0,    0,...T....|"]*2
lines[90:105] = ["| 4900,-3500,....G.A.|"]*15
lines[105:115] = ["|    0,    0,.....R..|"]*10
lines[115:] = ["|    0,    0,.......C|"]*15
first = run("input", "test", lines, files, "--screenshot", "99=action.tga", "--screenshot", "112=reload.tga")
save = out / "ghost-save.zip"
with zipfile.ZipFile(save, "w") as z:
    for name, size in (("eeprom.bin", 4352), ("sram.bin", 180224)):
        assert (first/"nv"/name).stat().st_size == size
        z.write(first/"nv"/name, name)
second = run("restore", "test", lines, files+[entry(save, "savedata")], "--state-file-roundtrip", "93")
for name in ("eeprom.bin", "sram.bin"):
    assert (first/"nv"/name).read_bytes() == (second/"nv"/name).read_bytes()
assert (first/"frame.tga").read_bytes() == (second/"frame.tga").read_bytes()

# Keep the hardware-dependent post-Start check separate from the save test.
lines = [neutral]*int(os.getenv("GHOST_FRAMES", "450" if os.getenv("GHOST_LONG") else "135"))
for i in (65, 120):
    lines[i:i+3] = ["|    0,    0,.C......|"]*3
for i in range(145, len(lines)-3, 75):
    lines[i:i+3] = ["|    0,    0,S.......|"]*3
run("normal", "normal", lines, files)
