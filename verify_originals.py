"""Validate the 0.4.3 package, original mounts and rendered route."""
from abc_project import core, demos, digest, out, play
import json, struct, sys, zipfile
from PIL import Image

with zipfile.ZipFile(core) as z:
    config=json.loads(z.read("waterbox.config"))
    assert (config["kind"],config["coreName"])==("game","LinuxLoader")
    assert config["systemNames"]=={config["systemId"]:"After Burner Climax"}
    assert [s["id"] for s in json.loads(z.read("file_slots.json"))["slots"]]==["game","data"]

manual,route=demos()
for project in (manual,route):
    with zipfile.ZipFile(project) as z:
        files=json.loads(z.read("project.json"))["files"]
    names={f["name"] for f in files}
    assert len(names)==len(files)
    assert {"abc","eeprom.bin","sram.bin","spr_select.bin","kub01_tex.bin"}<=names
    assert not any(n.endswith((".elf",".pack",".nv")) for n in names)

if "--check-only" not in sys.argv:
    from route_check import limit_cpu
    limit_cpu()
    play(manual,"--frames","116","--dump","Boot=original043.bin","--screenshot","115=manual043.tga")
    play(route,"--frames","380","--dump","Boot=route043.bin","--screenshot","215=select043.tga","--screenshot","379=route043.tga")
for stem,frames in (("original043",116),("route043",380)):
    data=(out/(stem+".bin")).read_bytes()
    header=struct.unpack_from("<11I",data)
    stats=struct.unpack_from("<16I",data,300)
    print(stem,header[8:10],stats[3:9],data[44:124].split(b"\0")[0],data[172:300].split(b"\0")[0])
    assert header[8:10]==(0,frames)
    assert stats[3]>=frames*3//4 and not (stats[4] or stats[5] or stats[8])
    assert stats[12]==stats[13]
for label in ("manual","select","route"):
    pic=Image.open(out/(label+"043.tga")).convert("RGB")
    assert pic.size==(640,480)
    assert len(pic.getcolors(400000)) > (20 if label=="manual" else 5000)
    pic.save(out/f"ABC-{label}-043.png")
print("OK",digest,len(files))
