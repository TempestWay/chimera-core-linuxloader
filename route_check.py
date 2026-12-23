"""One Windows-only route probe. Enforce a hard CPU cap before starting Chimera."""
import ctypes as c
from ctypes import wintypes as w
import struct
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
    _,route=demos()
    play(route,"--screenshot","115=zipidle.tga","--frames","800","--dump","Boot=zipflight.bin","--screenshot","799=zipflight.tga",
         "--screenshot","215=zipflight215.tga","--screenshot","500=zipflight500.tga","--screenshot","690=zipflight690.tga")
    b=(out/"zipflight.bin").read_bytes()
    print("pc/steps/error/frame",*[hex(x) for x in struct.unpack_from("<4I",b,24)])
    print(b[44:124].split(b"\0")[0],b[172:300].split(b"\0")[0],struct.unpack_from("<16I",b,300))
    print("fault/return/arguments",*[hex(x) for x in struct.unpack_from("<7I",b,128)])

    if struct.unpack_from("<I",b,32)[0]:
        raise SystemExit("Guest stopped before completing the route probe")
