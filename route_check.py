"""One Windows-only route probe. Enforce a hard CPU cap before launching Chimera."""
import ctypes as c
from ctypes import wintypes as w
import struct
import subprocess
import zipfile
import tempfile
from abc_project import out, play, demos

def limit_cpu():
    k = c.WinDLL("kernel32", use_last_error=True)
    k.CreateJobObjectW.restype = w.HANDLE
    k.SetInformationJobObject.argtypes = [w.HANDLE, c.c_int, w.LPVOID, w.DWORD]
    k.AssignProcessToJobObject.argtypes = [w.HANDLE, w.HANDLE]
    k.SetPriorityClass.argtypes = [w.HANDLE,w.DWORD]
    job = k.CreateJobObjectW(None, None)
    limit = (w.DWORD * 2)(0x1 | 0x4, 200)  # ENABLE | HARD_CAP, hundredths of one percent
    if not (job and k.SetInformationJobObject(job, 15, limit, c.sizeof(limit))
            and k.AssignProcessToJobObject(job, -1) and k.SetPriorityClass(-1, 0x40)):
        raise c.WinError(c.get_last_error())
    print("CPU limit 2%, idle priority",flush=True)

if __name__ == "__main__":
    limit_cpu()
    from abc_project import project
    lines=["|.............|"]*800
    lines[150:154]=["|.C...........|"]*4
    lines[170:173]=["|S............|"]*3
    lines[320:325]=["|....G........|"]*5
    route=project("Stream",lines)
    with tempfile.TemporaryDirectory(dir=out) as folder:
        path=out/ folder / "probe.chimeraProject"
        with zipfile.ZipFile(route) as src, zipfile.ZipFile(path,"w") as dst:
            dst.writestr("project.json",src.read("project.json"))
            dst.writestr("input.input",src.read("input.input"))
        play(path,"--frames","800","--dump","Boot=late.bin","--screenshot","799=late.tga","--screenshot","310=choose.tga","--screenshot","500=stream.tga")
    b=(out/"late.bin").read_bytes()
    print("pc/steps/error/frame",*[hex(x) for x in struct.unpack_from("<4I",b,24)])
    print(b[44:124].split(b"\0")[0],b[172:300].split(b"\0")[0],struct.unpack_from("<16I",b,300))
    print("fault/return/arguments",*[hex(x) for x in struct.unpack_from("<7I",b,128)])
