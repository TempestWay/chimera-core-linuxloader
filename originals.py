"""Identify the read-only ZIP mounted as the sole game file."""
import hashlib, json, os, zipfile
from pathlib import Path

out = Path(__file__).resolve().parent / "build"
out.mkdir(exist_ok=True)
game = Path(os.environ["ABC_ZIP"]).resolve(strict=True)

def index():
    with zipfile.ZipFile(game) as z:
        if z.getinfo("abc").CRC != 0x1FDAECD3:
            raise ValueError("Unexpected abc revision")
        with z.open("abc") as f:
            if hashlib.file_digest(f,"sha1").hexdigest().upper() != "2DFFE9C8F6AD783547168820BC219B182906ECB6":
                raise ValueError("Unexpected abc digest")
    with game.open("rb") as f:
        sha = hashlib.file_digest(f,"sha1").hexdigest().upper()
    print(game.name,sha,game.stat().st_mtime_ns,flush=True)
    (out/"abc-paths.json").write_text(json.dumps(dict(files={game.name:str(game)},firmware={})))
    return [dict(name=game.name,sha1=sha,slot="game")]

if __name__=="__main__":
    index()
