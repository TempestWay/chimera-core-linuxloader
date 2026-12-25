"""Run the route probe at the normal process priority."""
import struct
from abc_project import out, play, demos

if __name__ == "__main__":
    _,route=demos()
    play(route,"--screenshot","115=zipidle.tga","--frames","1700","--dump","Boot=zipflight.bin","--screenshot","1699=zipflight.tga",
         "--screenshot","215=zipflight215.tga","--screenshot","500=zipflight500.tga","--screenshot","690=zipflight690.tga")
    b=(out/"zipflight.bin").read_bytes()
    print("pc/steps/error/frame",*[hex(x) for x in struct.unpack_from("<4I",b,24)])
    print(b[44:124].split(b"\0")[0],b[172:300].split(b"\0")[0],struct.unpack_from("<16I",b,300))
    print("fault/return/arguments",*[hex(x) for x in struct.unpack_from("<7I",b,128)])

    music, voices, stereo = struct.unpack_from("<3I",b,680)
    print("large ADX bytes, voice bytes, stereo frames",music,voices,stereo)
    if not music or voices<=2000000 or not stereo:
        raise SystemExit("Missing stream activity")
    if struct.unpack_from("<I",b,32)[0]:
        raise SystemExit("Guest stopped before completing the route probe")
