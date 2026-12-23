"""Validate the 0.5.0 package, original mounts and rendered route."""
from route_check import limit_cpu
from abc_project import game, core, demos, digest, out, play
import json, struct, sys, zipfile
from PIL import Image

limit_cpu()
with zipfile.ZipFile(core) as z:
    config=json.loads(z.read("waterbox.config"))
    assert (config["kind"],config["coreName"])==("game","LinuxLoader")
    assert config["systemNames"]=={config["systemId"]:"After Burner Climax"}
    slot,=json.loads(z.read("file_slots.json"))["slots"]
    assert slot["id"]=="game" and slot["formats"]==["zip"] and slot["min"]==slot["max"]==1

manual,route=demos()
for project in (manual,route):
    with zipfile.ZipFile(project) as z:
        files=json.loads(z.read("project.json"))["files"]
    item,=files
    assert item["name"]==game.name and item["slot"]=="game"
    play(project,"--frames","116","--dump","Boot="+project.stem+".bin",
         "--screenshot","115="+project.stem+".tga")
    stem,frames=project.stem,116
    data=(out/(stem+".bin")).read_bytes()
    header=struct.unpack_from("<11I",data)
    stats=struct.unpack_from("<16I",data,300)
    print(stem,header[8:10],stats[3:9],data[44:124].split(b"\0")[0],data[172:300].split(b"\0")[0])
    assert header[8:10]==(0,frames)
    assert stats[3]>=frames*3//4 and not (stats[4] or stats[5] or stats[8])
    assert stats[12]==stats[13]
    pic=Image.open(out/(stem+".tga")).convert("RGB")
    assert pic.size==(640,480) and len(pic.getcolors(400000))>20
    if project==manual:
        baseline=data,pic.tobytes()
    else:
        assert baseline==(data,pic.tobytes()), "Neutral boot mismatch"
print("OK",digest,len(files))
