"""Make portable projects with the original files as direct Chimera mounts."""
from originals import *
import subprocess, zipfile
runner = Path(os.getenv("CHIMERA_RUN",r"H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)\bin\chimera-run.exe"))
core = out / "linuxloader-062.chimeraCore"
digest = hashlib.sha256(core.read_bytes()).hexdigest()[:8]

def project(mode, inputs, files, boot="normal"):
    if boot not in ("normal","test"): raise ValueError("Invalid boot setting")
    if boot=="test": mode+="-Test"
    assets=hashlib.sha256(json.dumps(files,sort_keys=True).encode()).hexdigest()[:6]
    path=out/f"ABC-{mode}-ZIP-062-{digest}-{assets}.chimeraProject"
    if not path.exists():
        with zipfile.ZipFile(core) as package:
            config=json.loads(package.read("waterbox.config"))
        manifest=dict(id=os.urandom(8).hex(),title=config["systemNames"]["ABCLIMAX"],
            core=dict(name=config["coreName"],version=config["version"],sha1=hashlib.sha1(core.read_bytes()).hexdigest().upper()),
            rerecords=0, files=files,settings={"game":"ABCLIMAX","boot":boot,"renderer":"opengl-hw"},firmware=[],coreCache=[],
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
    subprocess.run([runner,"--project",path,core,"--files",game.parent,"--files",out,"--gpu",*args],cwd=out,check=True,timeout=1500)

def demos():
    files=index()
    lines=["|.............|"]*1700
    manual=project("Manual",lines[:116],files)
    lines[117:121]=["|.C...........|"]*4
    lines[136:139]=["|S............|"]*3
    lines[228:233]=["|....G........|"]*5
    lines[930:934]=["|S............|"]*4
    return manual, project("Carrier",lines,files)
if __name__=="__main__":
    demos()
