import json, zipfile
from pathlib import Path

with zipfile.ZipFile("build/linuxloader.chimeraCore") as z:
    assert z.testzip() is None
    assert set(z.namelist()) == {"windows/kit/SaveData.qml","core.wbx","waterbox.config","file_slots.json","languages/en.json","miniz.txt","default_keybinds.json"}
    cfg=json.loads(z.read("waterbox.config"))
    assert cfg["kind"]=="game" and cfg["systemNames"][cfg["systemId"]]=="After Burner Climax (1.0 Rev. A)"
    assert cfg["machineSetting"]=="game"
    machines={m["id"]:m for m in cfg["machines"]}
    assert set(machines)==set(cfg["systemNames"])=={"ABCLIMAX","GSEVO","RAMBO","HOTD4","HOTD4SP","HOTDEX","LGJ","LGJSP","OR2","VF5","VF5FS","VF5R","VT3"}
    assert machines["ABCLIMAX"]["input"]["name"]=="Flight"
    assert [m["label"] for m in cfg["machines"]]==sorted(cfg["systemNames"].values(),key=str.casefold)
    for key,width in (("LGJ",1360),("LGJSP",1024),("HOTD4SP",1024),("HOTDEX",1360)):
        assert (machines[key]["virtualWidth"],machines[key]["virtualHeight"])==(width,768)
    assert list(machines)==list(cfg["systemNames"])==cfg["settings"][0]["options"]
    ghost=machines["GSEVO"]
    assert (ghost["virtualWidth"],ghost["virtualHeight"])==(640,480)
    assert ghost["input"]["buttons"][-2:]==["P1 Action","P1 Change"]
    assert cfg["video"]["vsyncNumerator"]==60 and cfg["video"]["vsyncDenominator"]==1
    assert cfg["audio"]["samplesPerFrame"]*60==cfg["audio"]["rate"]
    gun=machines["HOTD4"]["input"]
    assert (cfg["video"]["width"],cfg["video"]["height"])==(1360,768)
    assert (machines["ABCLIMAX"]["virtualWidth"],machines["ABCLIMAX"]["virtualHeight"])==(640,480)
    assert (machines["HOTD4"]["virtualWidth"],machines["HOTD4"]["virtualHeight"])==(1280,768)
    rambo=machines["RAMBO"]
    assert (rambo["virtualWidth"],rambo["virtualHeight"])==(1360,768)
    assert rambo["input"]["axes"]==gun["axes"]
    assert rambo["input"]["buttons"]==gun["buttons"][:-1]+["P1 Rage"]
    assert gun["name"]=="Lightgun" and len(gun["axes"])==2
    bindings=json.loads(z.read("default_keybinds.json"))
    for axis,direction in zip(gun["axes"],"XY"):
        assert bindings["AllTrollersAnalog"]["Lightgun"][axis["name"]]["Value"]=="WMouse "+direction
    for button,key in (("Trigger","L"),("Reload","R"),("Grenade","M"),("Rage","M"),("Action","M")):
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
print("LinuxLoader thirteen-game package OK")

