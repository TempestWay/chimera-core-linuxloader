#include "syscall_arch.h"
#include <stddef.h>
#include <stdint.h>
#include "build/profile.h"

#define API __attribute__((visibility("default"), used))
typedef uint32_t U;
typedef uint8_t B;
void *memset(void *p, int c, size_t n) {
  volatile B *q = p;
  while (n--)
    *q++ = c;
  return p;
}
enum { BASE = 0x8048000, SIZE = 20719093, STACK = 0xbf600000 };
#define KEEP __attribute__((section(".bss.replay")))
static KEEP B file[SIZE + 1];
static B image[896 << 20], stack[9 << 20];
// GSE builds large mesh index lists on its loading thread. Reserve
// independent downward-growing stacks below the GSE heap.
enum { GS_STACK_BASE=0x0b000000, GS_STACK_SIZE=2<<20, GS_WORKERS=11 };
static KEEP U gunGame, rambo, ghost, testBoot;
enum { LGJ=1,LGJSP,HOTD4SP,HOTDEX,OR2,VF5,VF5FS,VF5R,VT3 };
#define CAB_SYS (shooter==VF5?0xb4d0000u:0xacd0000u)
#define PAD_GAME (shooter>=OR2)
static KEEP U shooter;
typedef struct { const char *path; U size,crc,profile; } GameElf;
static const GameElf shooterElf[]={
  {"lgj_final",12687190,0x0c3d3cc3,0xc697c4fb},
  {"lgjsp_app",12927939,0xdd8bb792,0x240beedc},
  {"elf/hod4M.elf",6584844,0x13e59583,0x7d6ab3e3},
  {"elf/hodexRI.elf",9544868,0xfb41ff26,0x20115a92},
  {"elf/hod4testM.elf",350736,0x302feb00,0xae47a9fc},
  {"elf/hodextestR.elf",540827,0x0d33435b,0xd58a0053},
  {"or2g/disk0/Jennifer/Jennifer",2729110,0x8d54e246,0x4debd5f0},
  {"vf5",6001364,0xd409b70c,0x71722584},
  {"vf5",12036888,0xab70901c,0x7cee1d81},
  {"vf5",9879376,0xc3b2d2b0,0x079db39d},
  {"vt3_Lindbergh/vt3_Lindbergh",6543267,0xc13848dd,0x55345ed0},
  {"or2g/disk0/JenTest/JenTest",316848,0x81af5f1b,0x4ee20716},
  {"vt3_Lindbergh/vt3_testmode",2778431,0xebd8dcce,0xdd7c4fea},
};
static const GameElf *selectedElf(void){
  if(PAD_GAME)return shooterElf+(testBoot && shooter==OR2?11:testBoot && shooter==VT3?12:shooter+1);
  return shooterElf+shooter-1+(testBoot && shooter>=HOTD4SP?2:0);
}
static int aim[2];
#define VIDEO_W (shooter==OR2 && testBoot?800u:shooter==VT3?(testBoot?640u:1360u):shooter==HOTD4SP||shooter==LGJSP?1024u:ghost?640u:rambo||shooter==LGJ||shooter==HOTDEX?1360u:gunGame?1280u:640u)
#define VIDEO_H (gunGame && !ghost && ((shooter!=OR2 && shooter!=VT3) || !testBoot)?768u:480u)
static U pixels[1360 * 768], keys;
static int yielded, testEnded,ghostSwapped;
static U frameStartSteps, framePolls, polling;
// The Special cabinet draws both 1024-wide screens in one GLX window.
#define SURFACE_W (shooter==LGJSP && !testBoot ? 2048u : VIDEO_W)
static U raw[2048 * 768];
static short audioOut[1600];
static struct {
  U crc, segments, entry, imports, main, init, pc, steps, error, frames,
      buttons;
  char symbol[80];
  U stage, fault, ret, args[5], display, idle, width, height;
  char path[128];
  U board, jvs, gl, swaps, menu, limit, visible, changed, glErr, glOp, glArg,
      glRet, recvs, reqs, locks, mask, pkt[4];
  U shaders, controls[8][8], audioFrames, audioPeak, pbuffers, offPasses, reused, heapBytes, wakeups, adxOpens, adxReads, rounds, bgmBytes, voiceBytes, stereoFrames, clipSamples, lastRect[8], simultaneousStreams;
  U missed,logCount;char missing[48][96],log[48][96];
  U tsc, timers, voiceReads, voiceStart, voiceEnd, playCount[3], mono[3], textureUpdates, attenFrames, maxAtten, mutedFrames, attenCalls, pitchCalls, pitchNonzero, volumeCalls;
} boot;

static B *address(U);
static U word(const B *);
static U get(U);
static void put(U, U);
#include "board.h"
static int same(const char *, const char *);
#include "archive.h"
static U crc32(const B *,U);
#include "vfs.h"
static void initBoard(void) {
  // Reproducible power-on state, independent of previous sessions.
  memset(nv,0,sizeof nv);
  nv[14]=2;
  memcpy(nv+15,"A69E-01A12345678",16);
  for(U i=0;i<2;i++){
    B *eth=nv+0xb0+32*i;
    eth[8]=1; eth[12]=10; eth[15]=1+i;
    eth[16]=eth[17]=eth[18]=255;
  }
  const B credit[]={24,9,1,0,1,0,1,0,1,1,0,1,1,1,1,1,1,1,1,1};
  memcpy(nv+0x120,credit,sizeof credit);
  if(shooter==LGJSP || shooter==HOTD4SP || shooter==HOTDEX)nv[0x124]=0;
  const U sections[][2]={{0,32},{0xa0,16},{0xb0,32},{0xd0,32},{0x100,64}};
  for(int i=0;i<5;i++){
    B *dst=nv+sections[i][0];
    U check=~crc32(dst+4,sections[i][1]-4);
    memcpy(dst,&check,4);
  }
  memcpy(nv+512,nv,512);

  // ABC cabinet EEPROM record. Use a fixed clock and calibrated axes on
  // every cold start. Blank game settings select a motorized cabinet.
  if(gunGame)return;
  B *cfg=nv+4096;
  memcpy(cfg+4,"SBJJ000\0ABCX",12);
  cfg[20]=60;
  cfg[24]=0xef; cfg[25]=3;
  cfg[36]=0xe9; cfg[37]=3;
  const B options[]={2,3,1,2,1,0,0,1};
  const B calibration[]={0x36,0x77,0xb4,0x57,152,216,82,128,172,128,24,24};
  memcpy(cfg+40,options,sizeof options);
  memcpy(cfg+60,calibration,sizeof calibration);
  memset(cfg+72,0x50,56);
  const U records[][2]={{32,72},{28,72},{0,128}};
  for(int i=0;i<3;i++){
    U base=records[i][0], check=~crc32(cfg+base+4,records[i][1]-base-4);
    memcpy(cfg+base,&check,4);
  }
  memcpy(cfg+128,cfg,128);
}
static KEEP U elfSize,elfCrc,profile;
static int openGame(void) {
  long fd=__syscall2(2,(long)"rom",0);
  if(fd<0)return 0;
  int ok=scanZip(fd);
  __syscall1(3,fd);
  if(!ok)return 0;
  U id=lookupEntry(ghost?"vsg_l/vsg":rambo?"elf/ramboM.elf":gunGame?(testBoot?"elf/hod4testM.elf":"elf/hod4M.elf"):"abc");
  elfSize=ghost?3116173:rambo?5117667:gunGame?(testBoot?262540:6942064):SIZE;
  elfCrc=ghost?0xaa19f0c1:rambo?0xf91a93c0:gunGame?(testBoot?0x6da6e511:0x42eed61a):0x1fdaecd3;
  profile=ghost?0x455edaec:rambo?0x048f49dd:gunGame?(testBoot?0x6210582b:0xe213414d):PROFILE_CRC;
  if(shooter){
    const GameElf *e=selectedElf();
    id=lookupEntry(e->path);elfSize=e->size;elfCrc=e->crc;profile=e->profile;
  }
  if(!id || entries[id-1].size!=elfSize || entries[id-1].crc!=elfCrc ||
     !readEntry(id,0,file,elfSize))return 0;
  initBoard();
  return 1;
}
static U crc32(const B *p, U n) {
  U c = ~0u;
  while (n--) {
    c ^= *p++;
    for (int i = 0; i < 8; i++)
      c = (c >> 1) ^ ((0 - (c & 1)) & 0xedb88320u);
  }
  return ~c;
}
static U word(const B *p) {
  return p[0] | p[1] << 8 | p[2] << 16 | (U)p[3] << 24;
}
static B *address(U a) {
  static B invalid[4];
  if (a - BASE <= sizeof image - 4)
    return image + (a - BASE);
  if (a - STACK <= sizeof stack - 4)
    return stack + (a - STACK);
  boot.fault = a;
  boot.error = 1;
  return invalid;
}
static U get(U a) { return word(address(a)); }
static void put(U a, U x) {
  B *p = address(a);
  for (int i = 0; i < 4; i++)
    p[i] = x >> (8 * i);
}
static U dynamic[24];
static int mapElf(void) {
  if (word(file) != 0x464c457f || file[4] != 1 || file[5] != 1 ||
      word(file + 16) != 0x30002 || crc32(file, elfSize) != elfCrc)
    return 0;
  U table = word(file + 28), dyn = 0, len = 0;
  if (table > elfSize - 32u * file[44] || file[42] != 32 || file[45])
    return 0;
  for (int i = 0; i < file[44]; i++) {
    B *ph = file + table + 32 * i;
    U off = word(ph + 4), va = word(ph + 8), n = word(ph + 16),
      size = word(ph + 20);
    if (word(ph) == 2) {
      dyn = va;
      len = n;
    }
    if (word(ph) != 1)
      continue;
    if (n > size || n > elfSize || off > elfSize - n || size > sizeof image ||
        va - BASE > sizeof image - size)
      return 0;
    B *dst = image + (va - BASE);
    for (U j = 0; j < size; j++)
      dst[j] = j < n ? file[off + j] : 0;
    boot.segments++;
  }
  boot.crc = crc32(image + 10, 0x4000);
  if (boot.crc != profile || !dyn || len > 4096)
    return 0;
  if(shooter==VF5FS || shooter==VF5 || (shooter && shooter<=HOTD4SP && !testBoot)){
    const struct StartupRecord *records=shooter==VF5FS?VF5FS_startup:shooter==VF5?VF5_startup:shooter==LGJ?LGJ_startup:shooter==LGJSP?LGJSP_startup:HOTD4SP_startup;
    U count=shooter==VF5FS?sizeof VF5FS_startup/sizeof *records:shooter==VF5?sizeof VF5_startup/sizeof *records:shooter==HOTD4SP?2:1;
    for(U j=0;j<count;j++){
      U offset=records[j].addr-BASE,size=records[j].size;
      if(size>sizeof records[j].data || offset>sizeof image-size)return 0;
      memcpy(image+offset,records[j].data,size);
    }
  }
  if(rambo){
    // libstdc++ copy relocations for this exact i386 build.
    put(0x8427c60,0x3ffffffc);
    put(0x8427b44,0x8427ca4);put(0x8427b48,0x8427cb8);
    put(0x8427c98,144);
  }
  if(gunGame && !rambo && !ghost && !shooter && !testBoot){
    if(HOTD4_RECORD-BASE>sizeof image-sizeof hotd4Record)return 0;
    memcpy(image+(HOTD4_RECORD-BASE),hotd4Record,sizeof hotd4Record);
  }
  for (U i = 0; i + 8 <= len; i += 8) {
    U tag = get(dyn + i);
    if (!tag)
      break;
    if (tag < 24)
      dynamic[tag] = get(dyn + i + 4);
  }
  boot.imports = dynamic[2] / 8;
  boot.pc = boot.entry = word(file + 24);
  return !boot.error && dynamic[23] && dynamic[5] && dynamic[6] &&
         boot.imports <= 4096;
}

// Resolve a PLT jump through DT_JMPREL, DT_SYMTAB and DT_STRTAB.
static int resolve(U slot) {
  U first = get(dynamic[23]), index = (slot - first) / 4;
  for (U i = index < boot.imports && get(dynamic[23] + 8 * index) == slot
                 ? index
                 : 0;
       i < boot.imports; i++) {
    U rel = dynamic[23] + 8 * i;
    if (get(rel) != slot)
      continue;
    U info = get(rel + 4);
    if ((info & 255) != 7)
      return 0;
    U name = dynamic[5] + get(dynamic[6] + 16 * (info >> 8));
    for (U j = 0; j < sizeof boot.symbol - 1; j++) {
      boot.symbol[j] = *address(name + j);
      if ((rambo||ghost||shooter) && j==sizeof boot.symbol-2)boot.symbol[j]=0;
      if (!boot.symbol[j])
        return !boot.error;
    }
  }
  return 0;
}
static int same(const char *a, const char *b) {
  while (*a && *a == *b) {
    a++;
    b++;
  }
  return *a == *b;
}
#include "saves.h"
#include "panel.h"
#include "startup.h"
API void _start(void) {}
static int startGame(void) {
  if (!mapElf())
    return 0;
  if(gunGame)heap=ghost?GS_STACK_BASE+GS_WORKERS*GS_STACK_SIZE:rambo||shooter?0x0ad00000:0x0a800000;
  if(shooter==VF5)heap=0xb500000;
  // i386 libstdc++ copy relocations, basic_string::_Rep::_S_max_size.
  if(shooter==VF5FS){
    put(0x8bb27c4,0x3ffffffc);put(0x8bb27c8,0xffffffE);
    // GCC i386 string stream VTT copy relocations used by inline destructors.
    put(0x8bb24f8,44);put(0x8bb26f0,48);put(0x8bb2808,144);
    for(U i=0;i<4;i++){
      put(0x8bb2728+4*i,i<2?0x8bb2814:0x8bb2828);
      put(0x8bb2748+4*i,i<2?0x8bb2504:0x8bb2518);
      put(0x8bb27e0+4*i,i<2?0x8bb26fc:0x8bb2710);
    }
  }
  if(shooter==VF5R){
    put(0x89a7094,0x3ffffffc);
    put(0x89a70d0,144);put(0x89a6fbc,0x89a70dc);put(0x89a6fc0,0x89a70f0);
    put(0x89a6d78,44);put(0x89a6f80,48);
    put(0x89a70ac,0x89a6f8c);put(0x89a70b0,0x89a6fa0);
    put(0x89a6fdc,0x89a6d84);put(0x89a6fe0,0x89a6d98);
  }
  sp = STACK + sizeof stack - 64;
  int passTest=testBoot && shooter!=VT3 && shooter!=OR2;
  put(sp, passTest ? 2 : 1);
  if(passTest){
    put(sp+8,sp+52);
    put(sp+52,0x742d); // argv[1] = "-t"
  }
  put(sp + 4, sp + 32);
  if(PAD_GAME){
    const char *exe=selectedElf()->path;
    for(const char *q=exe;*q;q++)if(*q=='/')exe=q+1;
    U dst=(CAB_SYS+0x7400);
    put(sp+4,dst);
    while(*exe)*address(dst++)=*exe++;
    *address(dst)=0;
    if(shooter>=VF5 && shooter<=VF5R){
      put(sp,testBoot?3:2);put(sp+8,(CAB_SYS+0x7440));put((CAB_SYS+0x7440),0x73662d);
      if(testBoot)put(sp+12,sp+52);
    }
  }else if(shooter){
    const char *exe=selectedElf()->path+(shooter>=HOTD4SP?4:0);
    if(shooter==HOTDEX){
      for(U i=0;i<19 && exe[i];i++)*address(sp+32+i)=exe[i];
    }else{
      // xinit launches HOTD4 Special by absolute path. The Jungle rc
      // scripts launch ./lgj_final or ./lgjsp_app from /home/disk0.
      U dst=(CAB_SYS+0x7400),i=0;
      const char *dir=shooter==HOTD4SP?"/home/disk0/elf/":"./";
      put(sp+4,dst);
      while(dir[i]){*address(dst+i)=dir[i];i++;}
      while(*exe)*address(dst+i++)=*exe++;
      *address(dst+i)=0;
    }
  }else if(ghost)memcpy(address(sp+32),"vsg",4);
  else if(rambo)memcpy(address(sp+32),"ramboM.elf",11);
  else if(gunGame)memcpy(address(sp+32),testBoot?"hod4testM.elf":"hod4M.elf",testBoot?14:10);
  else put(sp + 32, 0x636261);
  return 1;
}
API const char *GetLoadError(void) {
  if(shooter)return saveError?"Invalid save for selected game":"Check the ZIP and revision for the selected game";
  if(ghost)return saveError?"Invalid Ghost Squad save":"Expected Ghost Squad Evolution ZIP with vsg_l/vsg";
  if(rambo)return saveError?"Invalid Rambo save":"Expected original Rambo (1.0) ZIP with elf/ramboM.elf";
  if(gunGame)return saveError?"Invalid HOTD4 save":"Expected HOTD4 ZIP containing elf/hod4M.elf and elf/hod4testM.elf";
  if(saveError)return "Invalid ABC save data. Use the exported ZIP or matching eeprom.bin and sram.bin.";
  return "Expected After Burner Climax ZIP with abc, rom/ and shader/ at the root";
}
extern B abc_zero[], abc_zero_end[], abc_data[], abc_data_end[];
static KEEP B initialData[32768], initialNV[sizeof nv];
enum { HISTORY = 1 << 20 };
static KEEP uint16_t history[HISTORY];
static KEEP int16_t aimHistory[HISTORY][2];

static void copyBytes(B *dst, const B *src, size_t n) {
  for (size_t i = 0; i < n; i++)
    dst[i] = src[i];
}
API int Init(void) {
  size_t size = (uintptr_t)abc_data_end - (uintptr_t)abc_data;
  selectMachine();
  if (size > sizeof initialData || !openGame())
    return 0;
  if(!loadSettingsAndSaves()){saveError=1;return 0;}
  copyBytes(initialData, abc_data, size);
  copyBytes(initialNV, nv, sizeof nv);
  return startGame();
}
static void runFrame(void) {
  if(testEnded)return;
  frameStartSteps=boot.steps;
  framePolls=polling=ghostSwapped=0;
  boot.frames++;
  if ((keys & 2) && !(boot.buttons & 2))
    coins++;
  boot.buttons = keys;
  // The two front-panel switches are active low.
  // Active-low monitor switches 4, 5 and 6 use the single panel size.
  U panelBits=gunGame && !ghost?0x9fc:0xf9c;
  if(shooter==OR2)panelBits=0xdfc;
  if(shooter==LGJ || shooter==VT3)panelBits=0x1fc; // 1360 x 768
  if(shooter==LGJSP || shooter==HOTD4SP)panelBits=0xbfc; // 1024 x 768
  ports[0x538] = panelBits & ~(((keys & 4) << 1) | ((keys & 8) >> 1));
  if (yielded) {
    if(yielded==1){
      if(PAD_GAME && !boot.display && boot.idle){
        push(0xffffffb4);boot.pc=boot.idle;
      }else{
        push(0xffffffc0);boot.pc=boot.display;
      }
    }
    yielded=0;
    tickWorkers();
  }else if((ghost||rambo||shooter) && !current && !boot.error && boot.frames>1){
    // Rambo starts audio workers before the first buffer swap.
    tickWorkers();
  }
  // Bound the cost of a host call while the game streams level assets.
  for (int i = 0; i < 50000000 && !boot.error && !yielded && !testEnded && !polling; i++)
    step();
  if(testEnded){
    memset(audioOut,0,sizeof audioOut);
    for(U i=0;i<VIDEO_W*VIDEO_H;i++)pixels[i]=0xff101c2a;
    text(42,160,shooter?"LinuxLoader / Test complete":ghost?"Ghost Squad Evolution / Test complete":rambo?"Rambo / Test complete":gunGame?"HOTD4 / Test complete":"After Burner Climax / Test complete",0xff62dfc1);
    text(42,218,"Game > Export Save Data",0xffffffff);
    text(42,260,"Start a normal project with the ZIP.",0xffffffff);
    return;
  }
  if (yielded) boot.limit = 0;
  if (!yielded && !boot.error)
    boot.limit = boot.pc;
  boot.locks = get(0xa0a1800);
  boot.mask = get(0xa0a1804);
  if((rambo||ghost||shooter) && boot.error){
    if(shooter && boot.missed<48){
      U frame=r[5];
      for(U j=0;j<16 && glSpan(frame,8);j++){
        memcpy(boot.missing[47]+4*j,address(frame+4),4);
        U prev=get(frame);if(prev<=frame)break;frame=prev;
      }
    }
    for(U i=0;i<8;i++)boot.controls[0][i]=r[i];
    for(U i=0;i<56 && glSpan(sp+4*i,4);i++)boot.controls[1+i/8][i%8]=get(sp+4*i);
  }else if(gunGame)for(U i=0;i<=created;i++){
    boot.controls[i/2][i%2*4]=tasks[i].pc;
    boot.controls[i/2][i%2*4+1]=tasks[i].wake;
    boot.controls[i/2][i%2*4+2]=tasks[i].wait;
    boot.controls[i/2][i%2*4+3]=tasks[i].parent;
  }
  boot.heapBytes=heap-BASE;
  mixFrame();
  memcpy(boot.lastRect,&rects[1],32);
  boot.gl = glCalls;
  if (!boot.swaps && boot.error)
    panel();
}
// A fresh driver context cannot use the GL names stored in a CPU snapshot.
// Recreate the game resources in their original order from recorded inputs.
API void StateLoaded(void){
  if(gpu && screen && boot.swaps && gpu(477,(uint64_t)&screen,0,0,0,0))
    restoreColor();
}
API void FrameAdvance(uint64_t ticks) {
  if (gpu && screen && !gpu(477, (uint64_t)&screen, 0, 0, 0, 0)) {
    U frame = boot.frames, buttons = keys;
    int x=aim[0],y=aim[1];

    if (frame > HISTORY) {
      boot.error = 7;
      return;
    }
    memset(abc_zero, 0, (uintptr_t)abc_zero_end - (uintptr_t)abc_zero);
    copyBytes(abc_data, initialData, (uintptr_t)abc_data_end - (uintptr_t)abc_data);
    copyBytes(nv, initialNV, sizeof nv);
    __asm__ volatile ("" ::: "memory");
    if (!startGame()) {
      boot.error = 7;
      return;
    }
    for (U i = 0; i < frame && !boot.error; i++) {
      keys = history[i];
      if(gunGame){aim[0]=aimHistory[i][0];aim[1]=aimHistory[i][1];}
      runFrame();
    }
    keys = buttons;aim[0]=x;aim[1]=y;
  }
  if(gunGame && boot.frames<HISTORY){aimHistory[boot.frames][0]=aim[0];aimHistory[boot.frames][1]=aim[1];}
  if (boot.frames < HISTORY)
    history[boot.frames] = keys;
  runFrame();
}
API void SetButton(int i, int on) {
  if ((U)i < 32)
    keys = on ? keys | (1u << i) : keys & ~(1u << i);
}
API void SetAxis(int i, int value) {
  if(gunGame && (U)i<2)aim[i]=value < -10000?-10000:value>10000?10000:value;
}
API U *GetVideoBgra(void) { return pixels; }
API int GetVideoWidth(void) { return VIDEO_W; }
API int GetVideoHeight(void) { return VIDEO_H; }
API short *GetAudio(void) { return audioOut; }
API int GetAudioSampleCount(void) { return 800; }
API int GetMemoryDomainCount(void) { return 2; }
API const char *GetMemoryDomainName(int i) { return i ? "Image" : "Boot"; }
API void *GetMemoryDomainPtr(int i) {
  return i ? (void *)image : (void *)&boot;
}
API long GetMemoryDomainSize(int i) { return i ? sizeof image : sizeof boot; }
API int GetMemoryDomainWritable(int i) { return 0; }
