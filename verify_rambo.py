"""Exercise Rambo with the original ZIP, Chimera Input Test and Save Data."""
import os
import struct
import subprocess
import zipfile
from pathlib import Path

from PIL import Image
from hotd4_project import core, entry, out, project

runner = Path(os.getenv("CHIMERA_RUN", r"H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)\bin\chimera-run.exe"))
game = Path(os.environ["RAMBO_ZIP"])
with zipfile.ZipFile(game) as z:
    assert z.getinfo("elf/ramboM.elf").CRC == 0xF91A93C0
files = [entry(game, "game")]
neutral = "|    0,    0,.......|"


def run(label, mode, lines, mounts, *extra):
    dest = out / ("rambo-" + label)
    dest.mkdir(exist_ok=True)
    path = project(mounts, mode, lines, system="RAMBO")
    subprocess.run([runner, "--project", path, core, "--files", game.parent, "--files", out,
                    "--gpu", "--frames", str(len(lines)), "--dump", "Boot=boot.bin",
                    "--screenshot", f"{len(lines)-1}=frame.tga", "--export-savedata", "nv", *extra],
                   cwd=dest, check=True, timeout=1800)
    boot = (dest/"boot.bin").read_bytes()
    assert struct.unpack_from("<2I", boot, 32) == (0, len(lines)), boot[44:124]
    assert struct.unpack_from("<I", boot, 312)[0] >= len(lines)*9//10
    with Image.open(dest/"frame.tga") as im:
        assert im.size == (1360, 768) and im.convert("RGB").getbbox()
    print(label, "OK")
    return dest


lines = [neutral]*130
lines[22:25] = ["|    0,    0,..V....|"]*3
lines[39:42] = ["|    0,    0,...T...|"]*3
lines[72:90] = ["| 5000,-4000,......N|"]*18
lines[90:110] = ["|    0,    0,.....R.|"]*20
lines[110:] = ["|    0,    0,....G..|"]*20
first = run("input", "test", lines, files, "--screenshot", "86=rage.tga", "--screenshot", "109=reload.tga")
# Compare the two player-one indicators against their own OFF pixels.
def indicators(name):
    with Image.open(first/name) as im:
        return tuple(im.crop((694, y, 760, y+22)).tobytes() for y in (135, 160))


trigger = indicators("frame.tga")
rage = indicators("rage.tga")
idle = indicators("reload.tga")
assert trigger[0] != idle[0] == rage[0]
assert rage[1] != idle[1] == trigger[1]
save = out / "rambo-save.zip"
with zipfile.ZipFile(save, "w") as z:
    for name, size in (("eeprom.bin", 4352), ("sram.bin", 180224)):
        assert (first/"nv"/name).stat().st_size == size
        z.write(first/"nv"/name, name)
second = run("restore", "test", lines, files+[entry(save, "savedata")], "--state-file-roundtrip", "93")
for name in ("eeprom.bin", "sram.bin"):
    assert (first/"nv"/name).read_bytes() == (second/"nv"/name).read_bytes()
assert (first/"frame.tga").read_bytes() == (second/"frame.tga").read_bytes()
run("normal", "normal", [neutral]*int(os.getenv("RAMBO_FRAMES", "1300")), files)

if os.getenv("RAMBO_LONG"):
    lines = [neutral]*4850
    for i in (3420, 3500, 3580):
        lines[i:i+3] = ["|    0,    0,.C.....|"]*3
    for i in range(3610, len(lines)-4, 90):
        lines[i:i+3] = ["|    0,    0,S......|"]*3
    for i in range(3900, len(lines)):
        if i%60 < 35 and "S" not in lines[i]:
            lines[i] = "|    0,    0,....G..|"
    run("stage1", "normal", lines, files, "--screenshot", "3600=title.tga",
        "--screenshot", "3750=opening.tga", "--screenshot", "4400=stage.tga")
