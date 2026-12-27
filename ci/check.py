import json, zipfile
from pathlib import Path

with zipfile.ZipFile("build/linuxloader-062.chimeraCore") as z:
    assert z.testzip() is None
    assert set(z.namelist()) == {"windows/kit/SaveData.qml","core.wbx","waterbox.config","file_slots.json","languages/en.json","miniz.txt","default_keybinds.json"}
    cfg=json.loads(z.read("waterbox.config"))
    assert cfg["kind"]=="game" and cfg["systemNames"][cfg["systemId"]]=="After Burner Climax (1.0 Rev. A)"
    assert cfg["machineSetting"]=="game"
    machines={m["id"]:m for m in cfg["machines"]}
    assert set(machines)==set(cfg["systemNames"])=={"ABCLIMAX","HOTD4"}
    assert machines["ABCLIMAX"]["input"]["name"]=="Flight"
    assert [m["label"] for m in cfg["machines"]]==[
        "After Burner Climax (1.0 Rev. A)", "The House of the Dead 4 (2.0 Rev A)"]
    assert cfg["video"]["vsyncNumerator"]==60 and cfg["video"]["vsyncDenominator"]==1
    assert cfg["audio"]["samplesPerFrame"]*60==cfg["audio"]["rate"]
    gun=machines["HOTD4"]["input"]
    assert (cfg["video"]["width"],cfg["video"]["height"])==(1280,768)
    assert (machines["ABCLIMAX"]["virtualWidth"],machines["ABCLIMAX"]["virtualHeight"])==(640,480)
    assert (machines["HOTD4"]["virtualWidth"],machines["HOTD4"]["virtualHeight"])==(1280,768)
    assert gun["name"]=="Lightgun" and len(gun["axes"])==2
    bindings=json.loads(z.read("default_keybinds.json"))
    for axis,direction in zip(gun["axes"],"XY"):
        assert bindings["AllTrollersAnalog"]["Lightgun"][axis["name"]]["Value"]=="WMouse "+direction
    for button,key in (("Trigger","L"),("Reload","R"),("Grenade","M")):
        assert bindings["AllTrollers"]["Lightgun"]["P1 "+button].startswith("WMouse "+key)
    slots=json.loads(z.read("file_slots.json"))["slots"]
    assert [s["id"] for s in slots]==["game","savedata"]
    assert slots[1]["min"]==0 and slots[1]["max"]==2 and slots[1]["formats"]==["bin"]
    assert cfg["windows"][0]["id"]=="kit.savedata"
    assert slots[0]["formats"]==["zip"] and slots[0]["min"] == slots[0]["max"] == 1
    elf=z.read("core.wbx")
    assert len(elf)<4<<20, "Unexpected serialized heap"
    assert elf[:6]==b"\x7fELF\x02\x01" and elf[18:20]==b"\x3e\x00"
    for export in [b"GetSaveDataFileCount",b"GetSaveDataFileName",b"GetSaveDataFileSize",b"GetSaveDataFileBuffer",b"WindowRequest",b"WindowRequestBuffer",b"FrameAdvance",b"StateLoaded",b"SetGpuBridge",b"SetAxis",b"GetVideoWidth",b"GetVideoHeight",b"GetVideoBgra",b"Init"]:
        assert export+b"\0" in elf
print("LinuxLoader ABC + HOTD4 package OK")

