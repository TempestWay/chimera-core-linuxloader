"""Build local Chimera projects from the original HOTD4 archive, without extracting it."""
import hashlib
import json
import os
from pathlib import Path
import zipfile

out = Path(__file__).resolve().parent / "build"
core = out / "linuxloader.chimeraCore"


def entry(path, slot):
    with path.open("rb") as f:
        digest = hashlib.file_digest(f, "sha1").hexdigest().upper()
    return dict(name=path.name, slot=slot, sha1=digest)


def project(files, boot, lines=None, *, package=core, system="HOTD4"):
    if boot not in ("test", "normal"):
        raise ValueError(boot)
    with zipfile.ZipFile(package) as z:
        cfg = json.loads(z.read("waterbox.config"))
    desc = dict(name=cfg["coreName"], version=cfg["version"], sha1=entry(package, "")["sha1"])
    manifest = dict(title=cfg["systemNames"][system], core=desc, files=files,
                    settings=dict(game=system, boot=boot, renderer="opengl-hw"),
                    rerecords=0, firmware=[], coreCache=[], inputs=dict(columns=[]),
                    markers=[], branches=[])
    movie = "".join(line+"\n" for line in (lines or ["|    0,    0,.......|"]*3))
    key = hashlib.sha256((json.dumps(manifest, sort_keys=True)+movie).encode()).hexdigest()
    path = out / f"{system}-{boot}-{key[:10]}.chimeraProject"
    if not path.exists():
        manifest["id"] = os.urandom(8).hex()
        with zipfile.ZipFile(path, "x", zipfile.ZIP_DEFLATED) as z:
            z.writestr("project.json", json.dumps(manifest))
            z.writestr("input.input", movie)
    return path


def start_movie():
    # A short two-credit start, entirely recorded in Chimera's input stream.
    lines = ["|    0,    0,.......|"]*370
    for frame in (100, 185):
        lines[frame:frame+3] = ["|    0,    0,.C.....|"]*3
    lines[288:291] = ["|    0,    0,S......|"]*3
    return lines


if __name__ == "__main__":
    game = Path(os.environ["HOTD_ZIP"])
    with zipfile.ZipFile(game) as z:
        if (z.getinfo("elf/hod4M.elf").CRC, z.getinfo("elf/hod4testM.elf").CRC) != (0x42EED61A, 0x6DA6E511):
            raise ValueError("Unsupported HOTD4 archive")
    files = [entry(game, "game")]
    if os.getenv("HOTD_SAVE"):
        files.append(entry(Path(os.environ["HOTD_SAVE"]), "savedata"))
    for boot in ("normal", "test"):
        print(project(files, boot))
