import json, zipfile
from pathlib import Path

with zipfile.ZipFile("build/linuxloader-042.chimeraCore") as z:
    assert z.testzip() is None
    assert set(z.namelist()) == {"core.wbx","waterbox.config","file_slots.json","languages/en.json","JSMN.txt","default_keybinds.json"}
    cfg=json.loads(z.read("waterbox.config"))
    assert cfg["kind"]=="game" and cfg["systemNames"][cfg["systemId"]]=="After Burner Climax"
    slots=json.loads(z.read("file_slots.json"))["slots"]
    assert [s["id"] for s in slots]==["game","data"]
    assert slots[0]["formats"]==[""]
    elf=z.read("core.wbx")
    assert elf[:6]==b"\x7fELF\x02\x01" and elf[18:20]==b"\x3e\x00"
    for export in [b"FrameAdvance",b"SetGpuBridge",b"GetVideoBgra",b"Init"]:
        assert export+b"\0" in elf
print("ABC package OK")

resources = Path("abc-resources.txt").read_text().splitlines()
assert len(set(resources)) == len(resources)
assert all(Path(item).name == item and "/" not in item and chr(92) not in item for item in resources)
assert "blinn_vert_default.0000010110000.fp" in resources
print("Route resources OK")
