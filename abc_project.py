"""Make portable projects with the original files as direct Chimera mounts."""
from originals import *
import subprocess, zipfile
runner = Path(os.getenv("CHIMERA_RUN",r"H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)\bin\chimera-run.exe"))
core = out / "linuxloader-042.chimeraCore"
digest = hashlib.sha256(core.read_bytes()).hexdigest()[:8]

def project(mode, inputs):
    files=json.loads((out/"original-files.json").read_text())
    assets=hashlib.sha256(json.dumps(files,sort_keys=True).encode()).hexdigest()[:6]
    path=out/f"ABC-{mode}-Original-042-{digest}-{assets}.chimeraProject"
    if not path.exists():
        with zipfile.ZipFile(core) as package:
            config=json.loads(package.read("waterbox.config"))
        manifest=dict(id=os.urandom(8).hex(),title="After Burner Climax",
            core=dict(name=config["coreName"],version=config["version"],sha1=hashlib.sha1(core.read_bytes()).hexdigest().upper()),
            rerecords=0, files=files,settings={"renderer":"opengl-hw"},firmware=[],coreCache=[],
            inputs={"columns":[]},markers=[],branches=[])
        with zipfile.ZipFile(path,"x",zipfile.ZIP_DEFLATED) as z:
            z.writestr("project.json",json.dumps(manifest))
            z.writestr("input.input","".join(line+"\n" for line in inputs))
    with zipfile.ZipFile(path) as z:
        meta=json.loads(z.read("project.json"))
        if meta["files"]!=files: raise ValueError("Original files changed")
        print(path.name,meta["id"],flush=True)
    return path

def play(path,*args):
    locations=[s for folder in [*(game/d for d in reversed(folders)),game] for s in ("--files",folder)]
    subprocess.run([runner,"--project",path,core,*locations,"--gpu",*args],cwd=out,check=True,timeout=1500)

def demos():
    lines=["|.............|"]*800
    manual=project("Manual",lines[:116])
    lines[117:121]=["|.C...........|"]*4
    lines[136:139]=["|S............|"]*3
    lines[228:233]=["|....G........|"]*5
    return manual, project("Carrier",lines)
if __name__=="__main__":
    demos()
