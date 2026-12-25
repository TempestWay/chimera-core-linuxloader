import json, zipfile
from pathlib import Path

with zipfile.ZipFile("build/linuxloader-059.chimeraCore") as z:
    assert z.testzip() is None
    assert set(z.namelist()) == {"windows/kit/SaveData.qml","core.wbx","waterbox.config","file_slots.json","languages/en.json","miniz.txt","default_keybinds.json"}
    cfg=json.loads(z.read("waterbox.config"))
    assert cfg["kind"]=="game" and cfg["systemNames"][cfg["systemId"]]=="After Burner Climax"
    slots=json.loads(z.read("file_slots.json"))["slots"]
    assert [s["id"] for s in slots]==["game","savedata"]
    assert slots[1]["min"]==0 and slots[1]["max"]==2 and slots[1]["formats"]==["bin"]
    assert cfg["windows"][0]["id"]=="kit.savedata"
    assert slots[0]["formats"]==["zip"] and slots[0]["min"] == slots[0]["max"] == 1
    elf=z.read("core.wbx")
    assert elf[:6]==b"\x7fELF\x02\x01" and elf[18:20]==b"\x3e\x00"
    for export in [b"GetSaveDataFileCount",b"GetSaveDataFileName",b"GetSaveDataFileSize",b"GetSaveDataFileBuffer",b"WindowRequest",b"WindowRequestBuffer",b"FrameAdvance",b"StateLoaded",b"SetGpuBridge",b"GetVideoBgra",b"Init"]:
        assert export+b"\0" in elf
print("ABC package OK")

