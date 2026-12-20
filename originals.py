"""Index original Rev B files for Chimera, without repacking the game."""
import hashlib, json, os
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

root = Path(__file__).resolve().parent
game = Path(os.getenv("ABC_DIR", root.parent / "ABCLIMAX")).resolve()
out = root / "build"
out.mkdir(exist_ok=True)
folders = ("rom", "rom/as", "rom/movie", "rom/adx", "rom/adx/voice", "shader/asm")

def entry(path):
    with path.open("rb") as f:
        digest = hashlib.file_digest(f, "sha1").hexdigest().upper()
    return dict(name=path.name, sha1=digest, slot="game" if path.name=="abc" else "data")

def index():
    paths = [game / name for name in ("abc", "eeprom.bin", "sram.bin")]
    # The portable Nightly keeps mounted files open. Include the original ROM
    # tables and models, plus only the shader and voice variants used here.
    wanted=set((root/"abc-resources.txt").read_text().splitlines())
    paths += [p for d in folders for p in sorted((game/d).iterdir())
              if p.is_file() and (d in ("rom","rom/adx","rom/movie") or p.name in wanted)]
    missing=wanted.difference(p.name for p in paths)
    if missing:
        raise FileNotFoundError(sorted(missing))
    if len(paths) > 480:
        raise ValueError("Too many simultaneous mounts for Nightly 414da0c9")
    if len({p.name.casefold() for p in paths}) != len(paths):
        raise ValueError("Chimera requires unique basenames")
    with ThreadPoolExecutor(max_workers=8) as pool:
        files = list(pool.map(entry, paths))
    if files[0]["sha1"] != "2DFFE9C8F6AD783547168820BC219B182906ECB6":
        raise ValueError("Expected After Burner Climax Rev B")
    (out/"original-files.json").write_text(json.dumps(files))
    (out/"abc-paths.json").write_text(json.dumps(dict(files={p.name:str(p) for p in paths},firmware={})))
    print(len(files), game)
if __name__=="__main__":
    index()
