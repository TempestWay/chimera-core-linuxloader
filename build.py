import json, os, re, subprocess, zipfile
from pathlib import Path
from PIL import Image, ImageFont, ImageDraw

root = Path(__file__).resolve().parent
os.chdir(root)
out = Path("build")
out.mkdir(exist_ok=True)
miniz=Path(os.environ.get("MINIZ","build/miniz"))
# Only the freestanding inflate implementation, with no allocator or stdio.
common=(miniz/"miniz_common.h").read_text()
header=(miniz/"miniz_tinfl.h").read_text()
src=(miniz/"miniz_tinfl.c").read_text()
base = """#define MINIZ_NO_STDIO
#define MINIZ_NO_TIME
#define MINIZ_NO_MALLOC
#define MINIZ_EXPORT
#define MINIZ_LITTLE_ENDIAN 1
#define MINIZ_HAS_64BIT_REGISTERS 1
#define MINIZ_USE_UNALIGNED_LOADS_AND_STORES 0
#define assert(expr) ((void)0)
"""
(out/"inflate.inc").write_text(base+re.sub(r"(?m)^#include .*?$","",common+"\n"+header+"\n"+src))
kit = Path(os.getenv("MINIBOX","../../VCOP3/kit/extern/chimera-common-minibox")).resolve()
llvm = Path(os.getenv("ProgramFiles(x86)",""))/"Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/x64/bin"
source = Path(os.getenv("LINUXLOADER","../upstream-linuxloader")) / "src/loader"
profile = "AFTER_BURNER_CLIMAX_SBLR_REVB"
config = (source/"config/config.h").read_text(encoding="utf8")
crc = re.search(r"#define\s+"+profile+r"\s+(0x\w+)", config)[1]
if crc.lower() != "0xdb9d8396" or profile not in (source/"config/gameData.c").read_text(encoding="utf8"):
    raise ValueError("Unexpected LinuxLoader game profile")
(out/"profile.h").write_text(f"#define PROFILE_CRC {crc}u\n")

# Match the LinuxLoader cabinet ABI to each verified executable.
patches=(source/"patching/patch.c").read_text(encoding="utf8")
with (out/"profile.h").open("a") as f:
    f.write("struct StartupRecord {unsigned addr,size;unsigned char data[6];};\n")
    # Serve the same read-only PCI configuration as LinuxLoader's sharedOpen.
    header=(source/"hardware/lindbergh/pciData.h").read_text(encoding="utf8")
    values=header.split("pci_000[4096] = {",1)[1].split("}",1)[0]
    pci_bytes=bytes(int(v,16) for v in re.findall(r"0x[0-9a-fA-F]+",values))
    if len(pci_bytes)!=4096:
        raise ValueError("Incomplete PCI configuration")
    f.write("static const unsigned char pciCard[]={"+",".join(map(str,pci_bytes))+"};\n")
    for prefix,game_id in (("OR2","OUTRUN_2_SP_SDX_SBMB_REVA"),
                           ("VF5","VIRTUA_FIGHTER_5_SBLM"),
                           ("VF5FS","VIRTUA_FIGHTER_5_FINAL_SHOWDOWN_SBXX_REVB"),
                           ("VF5R","VIRTUA_FIGHTER_5_SBQU_R"),
                           ("VT3","VIRTUA_TENNIS_3_SBKX_REVC"),
                           ("ORTEST","OUTRUN_2_SP_SDX_SBMB_REVA_TEST2"),
                           ("VTTEST","VIRTUA_TENNIS_3_SBKX_REVC_TEST"),
                           ("ABC",profile),("HOTD4","THE_HOUSE_OF_THE_DEAD_4_SBLC_REVC"),("RAMBO","RAMBO_SBQL"),("GSEVO","GHOST_SQUAD_EVOLUTION_SBNJ"),
                           ("LGJ","LETS_GO_JUNGLE_SBLU_REVA"),("LGJSP","LETS_GO_JUNGLE_SBNR_SPECIAL"),
                           ("HOTD4SP","THE_HOUSE_OF_THE_DEAD_4_SPECIAL_SBLS_REVB"),("HOTDEX","THE_HOUSE_OF_THE_DEAD_EX_SBRC"),
                           ("EXTEST","THE_HOUSE_OF_THE_DEAD_EX_SBRC_TEST")):
        patch=patches.rsplit("case "+game_id+":",1)[1].split("break;",1)[0]
        hooks=dict((fn,addr) for addr,fn in re.findall(r"detourFunction\((0x[0-9a-fA-F]+), (amDongle\w+)\)",patch))
        for fn in ("amDongleInit","amDongleIsAvailable","amDongleUpdate"):
            f.write(f"#define {prefix}_{fn} {hooks[fn]}u\n")

        if prefix=="VF5":
            # Only the SBLM offline cabinet entries. Disk aliases belong to the VFS.
            stubs=re.findall(r'detourFunction\((0x[0-9a-fA-F]+), stubRetZero\)',patch)
            if len(stubs)!=5:raise ValueError("Unexpected SBLM offline callbacks")
            f.write("static const unsigned vfOffline[]={"+",".join(stubs)+"};\n")
        if prefix in ("LGJ","LGJSP","HOTD4SP","VF5","VF5FS"):
            # Include only the pinned loader's per-revision startup records.
            # Its window and driver fixes belong to the GL bridge instead.
            initial=patch.split("// Fixes",1)[0]
            records=re.findall(r'(?m)^\s*patchMemoryFromString\((0x[0-9a-fA-F]+),\s*"([0-9a-fA-F]+)"\)',initial)
            sizes={"LGJ":[2],"LGJSP":[6],"HOTD4SP":[2,1],"VF5":[5,1,5,4,4],"VF5FS":[1,1,1]}[prefix]
            if prefix=="VF5":
                records=[(addr,data) for addr,data in re.findall(r'patchMemoryFromString\((0x[0-9a-fA-F]+),\s*"([0-9a-fA-F]+)"\)',patch) if 0x80a3500<=int(addr,16)<0x80a3800]
            if prefix=="VF5FS":
                offline=patch.split("enableNetworkPatches)",1)[1].split("else",1)[1].split("stubReturn",1)[0]
                records=re.findall(r'patchMemoryFromString\((0x[0-9a-fA-F]+),\s*"([0-9a-fA-F]+)"\)',offline)
                f.write("#define FS_OFFLINE "+re.findall(r'detourFunction\((0x[0-9a-fA-F]+),',offline)[-1]+"u\n")
            if [len(bytes.fromhex(data)) for addr,data in records]!=sizes:
                raise ValueError("Unexpected startup profile for "+game_id)
            f.write(f"static const struct StartupRecord {prefix}_startup[]={{\n")
            for addr,data in records:
                f.write("{"+addr+"u,"+str(len(data)//2)+",{"+",".join(map(str,bytes.fromhex(data)))+"}},\n")
            f.write("};\n")
        if prefix=="RAMBO":
            for fn in ("amDongleUserInfoEx","amDongleIsDevelop"):
                f.write(f"#define RAMBO_{fn} {hooks[fn]}u\n")
            reload_addr=re.search(r'detourFunction\((0x[0-9a-fA-F]+), ramboGetReloadOn',patch)[1]
            f.write(f"#define RAMBO_RELOAD {reload_addr}u\n")
        if prefix=="HOTD4":
            # Import the per-revision compatibility record from the pinned loader.
            record=re.search(r'// Patch comparison check\s+patchMemoryFromString\((0x[0-9a-fA-F]+), "([0-9a-fA-F]+)"\)',patch)
            if not record or len(record[2])!=14:
                raise ValueError("Unexpected HOTD4 compatibility profile")
            f.write(f"#define HOTD4_RECORD {record[1]}u\n")
            f.write("static const unsigned char hotd4Record[]={"+",".join(map(str,bytes.fromhex(record[2])))+"};\n")

font = ImageFont.truetype("consola.ttf" if os.name=="nt" else "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", 20)
rows = []
for c in range(128):
    img = Image.new("1", (15,24))
    if c >= 32:
        ImageDraw.Draw(img).text((0,0),chr(c),font=font,fill=1)
    rows.append([sum(bool(img.getpixel((x,y)))<<x for x in range(15)) for y in range(24)])
(out/"font.h").write_text("static const unsigned short font[128][24]="+str(rows).replace("[","{").replace("]","}")+";")

(out/"ops.inc").write_bytes(Path("ci/ops.inc").read_bytes())
def run(*args):
    subprocess.run(args,check=True)

run("clang" if os.getenv("GITHUB_ACTIONS") or os.name!="nt" else llvm/"clang.exe","--target=x86_64-linux-musl","-O2","-ffreestanding","-fno-stack-protector",
    "-fPIE","-mcmodel=small","-mno-red-zone","-fvisibility=hidden",
    "-I",kit/"source/gl","-I",kit/"extern/musl/arch/waterbox","-I",kit/"extern/jsmn","-c","core.c","-o",out/"core.o")
zlib=Path(os.getenv("ZLIB_SRC","build/zlib"))
zobjs=[]
for unit in ["adler32","crc32","deflate","trees","inflate","inffast","inftrees","zutil","guest_zlib"]:
    obj=out/(unit+".o")
    run("clang" if os.getenv("GITHUB_ACTIONS") or os.name!="nt" else llvm/"clang.exe",
        "--target=x86_64-linux-musl","-O2","-ffreestanding","-fno-stack-protector",
        "-fPIE","-mcmodel=small","-mno-red-zone","-fvisibility=hidden","-DZ_SOLO","-I",zlib,
        "-c",Path("guest_zlib.c") if unit=="guest_zlib" else zlib/(unit+".c"),"-o",obj)
    zobjs.append(obj)
# Keep immutable game data and the input log outside the resettable guest state.
link = (kit/"source/guest/linkscript.T").read_text()
link = link.replace("*(.dynbss)", "*(.bss.replay) abc_zero = .; *(.dynbss)")
link = link.replace("*(COMMON)", "*(COMMON) abc_zero_end = .;")
link = link.replace("*(.data .data.*", "abc_data = .; *(.data .data.*")
link = link.replace(" .gnu.linkonce.d.*)", " .gnu.linkonce.d.*) abc_data_end = .;")
# Small-model code uses .data and .bss. Empty large-model output
# sections after .bss would serialize the entire zero-filled heap.
link=link[:link.index("  .lbss ")] + link[link.index("  _end = .;"):]
(out/"abc.T").write_text(link)
run("ld.lld.exe" if os.getenv("GITHUB_ACTIONS") else llvm/"ld.lld.exe","-static","--build-id=sha1","-T",out/"abc.T",
    "-o",out/"core.wbx",out/"core.o",*zobjs)
if (out/"core.wbx").stat().st_size > 4<<20:
    raise ValueError("Unexpected large guest binary, check BSS layout")
buttons = "Start Coin Service Test Gun Missile Climax Left Right Up Down Accelerate Slowdown".split()
names = ["P1 "+x for x in buttons]
cfg = dict(coreName="LinuxLoader",kind="game",systemId="ABCLIMAX",systemNames={"ABCLIMAX":"After Burner Climax (1.0 Rev. A)"},
    version="0.10.0",runsOn=["windows-x86_64"],romFile="rom",deterministic=False,memoryLayoutMiB=[1536,4,4,8,32],
    video=dict(glProfile="compatibility",drawEveryFrame=True,rebuildOnStateLoad=False,width=1360,height=768,vsyncNumerator=60,vsyncDenominator=1,getBgra="GetVideoBgra"),
    audio=dict(samplesPerFrame=800,channels=2,rate=48000,get="GetAudio"),
    input=dict(name="Flight",buttons=names,axes=[],mnemonics=dict(zip(buttons,"SCVTGMXLRUDAB"))),
    settings=[dict(name="renderer",type="enum",options=["opengl-hw"],default="opengl-hw"),
              dict(name="boot",type="enum",options=["normal","test"],default="normal")],firmware=[],
    windows=[dict(id="kit.savedata",menu="kit.savedata.menu",qml="windows/kit/SaveData.qml")])
gunButtons="Start Coin Service Test Trigger Reload Grenade".split()
gunAxes=[dict(name="P1 Aim "+a,min=-10000,max=10000,neutral=0,header=a) for a in "XY"]
gun=dict(name="Lightgun",buttons=["P1 "+b for b in gunButtons],axes=gunAxes,
         mnemonics=dict(zip(gunButtons,"SCVTGRN")))
cfg["systemNames"]["HOTD4"]="The House of the Dead 4 (2.0 Rev A)"
cfg["systemNames"]["RAMBO"]="Rambo (1.0)"
cfg["machineSetting"]="game"
cfg["machines"]=[dict(id="ABCLIMAX",when=["ABCLIMAX"],input=cfg["input"],virtualWidth=640,virtualHeight=480),
                 dict(id="HOTD4",when=["HOTD4"],input=gun,virtualWidth=1280,virtualHeight=768)]
ramboGun=dict(gun,buttons=gun["buttons"][:-1]+["P1 Rage"],
              mnemonics=dict(zip(gunButtons[:-1]+["Rage"],"SCVTGRN")))
cfg["machines"].append(dict(id="RAMBO",when=["RAMBO"],input=ramboGun,virtualWidth=1360,virtualHeight=768))
cfg["systemNames"]["GSEVO"]="Ghost Squad Evolution (1.0 Rev A)"
ghostGun=dict(gun,buttons=gun["buttons"][:-1]+["P1 Action","P1 Change"],
              mnemonics=dict(zip(gunButtons[:-1]+["Action","Change"],"SCVTGRAC")))
cfg["machines"].append(dict(id="GSEVO",when=["GSEVO"],input=ghostGun,virtualWidth=640,virtualHeight=480))
actionGun=dict(gun,buttons=gun["buttons"][:-1]+["P1 Action"],
               mnemonics=dict(zip(gunButtons[:-1]+["Action"],"SCVTGRA")))
for key,title,width,controls in [
    ("LGJ","Let's Go JUNGLE! Lost on the Island of Spice (1.0 Rev A)",1360,actionGun),
    ("LGJSP","Let's Go Jungle Special (1.0)",1024,actionGun),
    ("HOTD4SP","The House of the Dead 4 Special (1.0)",1024,gun),
    ("HOTDEX","The House of the Dead EX (Loving Deads) (1.0)",1360,actionGun)]:
    cfg["systemNames"][key]=title
    cfg["machines"].append(dict(id=key,when=[key],input=controls,virtualWidth=width,virtualHeight=768))
pads={}
for key,title,width,height,kind,extra in [
    ("OR2","OutRun 2 SP SDX (Original music) (1.003)",800,480,"Driving","Left Right Accelerate Brake GearUp GearDown View"),
    ("VF5","Virtua Fighter 5 (1.004)",1280,768,"Fighting","Up Down Left Right Guard Punch Kick"),
    ("VF5FS","Virtua Fighter 5 Final Showdown (1.000 Ver. B Offline)",1280,768,"Fighting","Up Down Left Right Guard Punch Kick"),
    ("VF5R","Virtua Fighter 5 R (1.001)",1280,768,"Fighting","Up Down Left Right Guard Punch Kick"),
    ("VT3","Virtua Tennis 3 (1.0 Rev A)",1360,768,"Tennis","Up Down Left Right Topspin Slice Lob")]:
    actions="Start Coin Service Test".split()+extra.split()
    controls=dict(name=kind,buttons=["P1 "+b for b in actions],axes=[],
                  mnemonics=dict(zip(actions,"SCVTLRABUDW" if key=="OR2" else "SCVTUDLRXYZ")))
    pads[kind]=dict(zip(controls["buttons"],("Number1 Number5 F2 F3 "+
        ("Left Right Up Down A Z X" if key=="OR2" else "Up Down Left Right Z X C")).split()))
    cfg["systemNames"][key]=title
    cfg["machines"].append(dict(id=key,when=[key],input=controls,virtualWidth=width,virtualHeight=height))
cfg["systemNames"]=dict(sorted(cfg["systemNames"].items(),key=lambda pair:pair[1].casefold()))
cfg["machines"].sort(key=lambda m:cfg["systemNames"][m["id"]].casefold())
for machine in cfg["machines"]:
    machine["label"]=cfg["systemNames"][machine["id"]]
cfg["settings"].insert(0,dict(name="game",type="enum",options=list(cfg["systemNames"]),default="ABCLIMAX"))
class Package(zipfile.ZipFile):
    def writestr(self, name, data):
        info=zipfile.ZipInfo(name)
        super().writestr(info,data,compress_type=zipfile.ZIP_DEFLATED)
    def write(self, path, name):
        self.writestr(name,path.read_bytes())
with Package(out/"linuxloader.chimeraCore","w",zipfile.ZIP_DEFLATED) as z:
    z.write(out/"core.wbx","core.wbx")
    z.write(miniz/"LICENSE","miniz.txt")
    z.writestr("waterbox.config",json.dumps(cfg))
    z.writestr("file_slots.json",json.dumps(dict(slots=[
        dict(id="game",title="slot.game",min=1,max=1,formats=["zip"],help="help.game"),
        dict(id="savedata",title="slot.savedata",min=0,max=2,formats=["bin"],help="help.savedata")])))
    w=kit/"source/guest/windows"
    z.write(w/"qml/SaveData.qml","windows/kit/SaveData.qml")
    z.writestr("languages/en.json",json.dumps(dict(texts={
        **json.loads((w/"languages/en.json").read_text(encoding="utf8"))["texts"],
        "slot.savedata":"Save data (optional)",
        "help.savedata":"Use the ZIP from Game > Export Save Data, or eeprom.bin and sram.bin.",
        "slot.game":"Original game ZIP","help.game":"Select the original ZIP for the chosen game."})))
    bindings=dict(AllTrollers={
        "Flight":dict(zip(names,"Number1 Number5 F2 F3 Z X C Left Right Up Down A S".split())),
        "Lightgun":dict(zip(gun["buttons"],["Number1","Number5","F2","F3","WMouse L","WMouse R","WMouse M, G"]))},
        AllTrollersAnalog={"Lightgun":{a["name"]:dict(Value="WMouse "+a["header"],Mult=1,Deadzone=0,
            ButtonBindPositive=None,ButtonBindNegative=None) for a in gunAxes}})
    bindings["AllTrollers"]["Lightgun"]["P1 Rage"]="WMouse M, G"
    bindings["AllTrollers"]["Lightgun"]["P1 Change"]="C"
    bindings["AllTrollers"]["Lightgun"]["P1 Action"]="WMouse M, G"
    bindings["AllTrollers"].update(pads)
    z.writestr("default_keybinds.json",json.dumps(bindings))
