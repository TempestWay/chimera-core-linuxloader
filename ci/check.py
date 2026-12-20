import json, zipfile
from pathlib import Path

with zipfile.ZipFile("build/linuxloader-043.chimeraCore") as z:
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
required = {
    "blinn_vert_default.0000010110000.fp",
    "blinn_vert_default.0101200000010.vp",
    "blinn_vert_default.0000010131000.fp",
    "deck_default.0.vp", "deck_default.0.fp", "deck_default.1.fp",
    "as_h010a010.bin", "as_h010a020.bin", "as_h010a030.bin", "as_h010a040.bin",
    "kub01_tex.bin", "spr_select.bin",
}
assert required.issubset(resources), required.difference(resources)
assert len({item.casefold() for item in resources}) == len(resources)
# The three root files are abc, eeprom.bin and sram.bin.
assert len(resources) + 3 <= 480, "Check the number of open files on 414da0c9"
print("Route resources OK")
