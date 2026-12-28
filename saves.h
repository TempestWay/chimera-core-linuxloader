// Only the two nonvolatile devices are portable between ABC projects.
#define JSMN_STATIC
#include "jsmn.h"

static int saveError;
#define EEPROM_BYTES ((int)eepromBytes())
API int GetSaveDataFileCount(void){return 2;}
API const char *GetSaveDataFileName(int i){
  return i==0?"eeprom.bin":i==1?"sram.bin":0;
}
API int64_t GetSaveDataFileSize(int i){
  return i==0?EEPROM_BYTES:i==1?(int)sramBytes():-1;
}
API const B *GetSaveDataFileBuffer(int i){
  return i==0?nv:i==1?nv+EEPROM_BYTES:0;
}

// The kit mounts settings and slot names as JSON. Only use top-level keys.
static KEEP char request[8192];
static KEEP jsmntok_t tokens[128];
static int parseRequest(int len){
  jsmn_parser parser;
  jsmn_init(&parser);
  int n=jsmn_parse(&parser,request,len,tokens,128);
  if(n<1 || tokens[0].type!=JSMN_OBJECT)return 0;
  for(int i=1;i<n;i++)if(tokens[i].type==JSMN_STRING)
    request[tokens[i].end]=0;
  return n;
}
static int field(int n,const char *key){
  for(int i=1;i+1<n;){
    if(same(request+tokens[i].start,key))return i+1;
    int end=tokens[i+1].end;
    i+=2;
    while(i<n && tokens[i].start<end)i++;
  }
  return 0;
}
static const char *stringField(int n,const char *key){
  int i=field(n,key);
  return i && tokens[i].type==JSMN_STRING?request+tokens[i].start:"";
}
static int readJson(const char *name){
  long fd=__syscall2(2,(long)name,0);
  if(fd<0)return 0;
  long n=__syscall3(0,fd,(long)request,sizeof request);
  __syscall1(3,fd);
  return n>0 && n<sizeof request?parseRequest(n):0;
}
static void selectMachine(void){
  int n=readJson("settings");
  testBoot=same(stringField(n,"boot"),"test");
  rambo=same(stringField(n,"game"),"RAMBO");
  ghost=same(stringField(n,"game"),"GSEVO");
  const char *id=stringField(n,"game");
  shooter=same(id,"LGJ")?LGJ:same(id,"LGJSP")?LGJSP:same(id,"HOTD4SP")?HOTD4SP:same(id,"HOTDEX")?HOTDEX:same(id,"OR2")?OR2:same(id,"VF5")?VF5:same(id,"VF5FS")?VF5FS:same(id,"VF5R")?VF5R:same(id,"VT3")?VT3:0;
  gunGame=shooter || ghost || rambo || same(stringField(n,"game"),"HOTD4");
}
static int loadSettingsAndSaves(void){
  int n=readJson("slots");
  if(!n)return 0;
  int a=field(n,"savedata");
  if(!a)return 1;
  if(tokens[a].type!=JSMN_ARRAY || a+tokens[a].size>=n)return 0;
  U seen=0;
  for(int j=1;j<=tokens[a].size;j++){
    if(tokens[a+j].type!=JSMN_STRING)return 0;
    const char *name=request+tokens[a+j].start;
    int i=same(name,"eeprom.bin")?0:same(name,"sram.bin")?1:-1;
    if(i<0 || (seen&(1u<<i)))return 0;
    seen|=1u<<i;
    long fd=__syscall2(2,(long)name,0);
    if(fd<0)return 0;
    U len=GetSaveDataFileSize(i);
    int ok=__syscall3(8,fd,0,2)==len && readAt(fd,0,nv+(i?EEPROM_BYTES:0),len);
    __syscall1(3,fd);
    if(!ok)return 0;
  }
  if(PAD_GAME)return 1;
  if(shooter){
    const char *code=shooter==LGJ?"SBLU":shooter==LGJSP?"SBNR":shooter==HOTD4SP?"SBLS":"SBRC";
    if(!(seen&1))return 1;
    U id=word((const B*)code);
    if(shooter!=LGJ && shooter!=LGJSP)return word(nv+4100)==id;
    // Jungle stores the revision at +4 and the game ID near the end.
    // The cabinet can recover from either intact copy after an interrupted save.
    U size=shooter==LGJ?44:76;
    for(U i=0;i<2;i++){
      const B *record=nv+4096+i*size;
      if(word(record+size-8)==id && word(record)==~crc32(record+4,size-4))return 1;
    }
    // Test mode can export a blank game section before the first assignment.
    for(U i=4096;i<EEPROM_BYTES;i++)if(nv[i])return 0;
    return 1;
  }
  if(ghost){
    for(U i=0;i<2;i++){
      B *cfg=nv+4096+128*i,*ram=nv+EEPROM_BYTES+0xc000+65536*i;
      if((seen&1) && (word(cfg+4)!=0x4a4a4253 || word(cfg+8)!=0x00303030 ||
         word(cfg+12)!=1000 || word(cfg)!=~crc32(cfg+4,124)))return 0;
      if((seen&2) && (word(ram+4)!=0x4a4a4253 || word(ram+12)!=0x58334356))return 0;
    }
    return 1;
  }
  if(gunGame){
    // Observed in original exports at +4 of each copy (SBJJ / SBLC).
    U gameId=rambo?0x4a4a4253:0x434c4253;
    if((seen&1) && (word(nv+4100)!=gameId || word(nv+4228)!=gameId))return 0;
    if(rambo && (seen&1) && word(nv+4104)!=0)return 0;
    if(seen&2)for(U i=0;i<4;i++)
      if(word(nv+EEPROM_BYTES+0xc004+384*i)!=gameId)return 0;
    return 1;
  }
  if(seen&2){
    const B *ram=nv+EEPROM_BYTES;
    U i=0;
    while(i<SRAM_BYTES && !ram[i])i++;
    if(i<SRAM_BYTES && word(ram+0xc00c)!=0x58434241 &&
       word(ram+0x1c00c)!=0x58434241)return 0;
  }
  for(int i=0;i<2;i++){
    B *p=nv+4096+128*i;
    if(word(p+12)!=0x58434241 || word(p)!=~crc32(p+4,124) ||
       word(p+28)!=~crc32(p+32,40) || word(p+32)!=~crc32(p+36,36))return 0;
  }
  return 1;
}

// Freestanding equivalent of the kit's SaveData.qml endpoint. Only write
// the temporary Waterbox mount handed to us for an explicit export.
static KEEP B saveZip[8192+JUNGLE_SRAM_BYTES+256];
static KEEP int didExport;
static B *zip16(B *p,U x){*p++=x; *p++=x>>8; return p;}
static B *zip32(B *p,U x){return zip16(zip16(p,x),x>>16);}
static U makeSaveZip(void){
  B *p=saveZip;
  U off[2],crc[2],central=0;
  // ZIP32, stored files, fixed DOS date. No host timestamps.
  for(int dir=0;dir<2;dir++){
    if(dir)central=p-saveZip;
    for(int i=0;i<2;i++){
      const char *name=GetSaveDataFileName(i);
      U len=GetSaveDataFileSize(i),nl=0;
      while(name[nl])nl++;
      const B *src=GetSaveDataFileBuffer(i);
      if(dir){
        p=zip32(p,0x02014b50);
        p=zip16(p,20);
      }else{
        off[i]=p-saveZip;
        crc[i]=crc32(src,len);
        p=zip32(p,0x04034b50);
      }
      p=zip16(p,20);
      p=zip32(p,0);
      p=zip32(p,0x210000);
      p=zip32(p,crc[i]);
      p=zip32(p,len);
      p=zip32(p,len);
      p=zip16(p,nl);
      p=zip16(p,0);
      if(dir){
        memset(p,0,10);p+=10;
        p=zip32(p,off[i]);
      }
      memcpy(p,name,nl);p+=nl;
      if(!dir){memcpy(p,src,len);p+=len;}
    }
  }
  U size=p-saveZip-central;
  p=zip32(p,0x06054b50);
  p=zip32(p,0);
  p=zip16(zip16(p,2),2);
  p=zip32(p,size);
  p=zip32(p,central);
  return zip16(p,0)-saveZip;
}
API uintptr_t WindowRequestBuffer(int32_t size){
  return size>=0 && size<sizeof request?(uintptr_t)request:0;
}
API uintptr_t WindowRequest(int32_t len){
  int n=WindowRequestBuffer(len)?parseRequest(len):0;
  if(!same(stringField(n,"window"),"kit.savedata"))
    return (uintptr_t)"{\"error\":\"kit.no_such_window\"}";
  const char *op=stringField(n,"op");
  if(same(op,"describe"))
    return (uintptr_t)"{\"properties\":[{\"name\":\"files\"},{\"name\":\"count\"},{\"name\":\"last\"},{\"name\":\"suggested\"}]}";
  if(same(op,"get")){
#define SAVE_INFO(ee,bytes) "{\"properties\":{\"files\":\"eeprom.bin (" ee ")\\nsram.bin (" bytes ")\",\"count\":2,\"suggested\":\"{game} {date}.zip\",\"last\":"
    if(EEPROM_BYTES==8192)
      return (uintptr_t)(didExport?SAVE_INFO("8192","262144") "\"Save ZIP\"}}":SAVE_INFO("8192","262144") "\"\"}}");
    if(sramBytes()==JUNGLE_SRAM_BYTES)
      return (uintptr_t)(didExport?SAVE_INFO("4352","262144") "\"Save ZIP\"}}":SAVE_INFO("4352","262144") "\"\"}}");
    return (uintptr_t)(didExport?SAVE_INFO("4352","180224") "\"Save ZIP\"}}":SAVE_INFO("4352","180224") "\"\"}}");
#undef SAVE_INFO
  }
  const char *path=stringField(n,"file");
  if(!same(op,"file") || !same(stringField(n,"purpose"),"export") ||
     !same(stringField(n,"mode"),"write") || !*path)
    return (uintptr_t)"{\"error\":\"kit.no_command\"}";
  didExport=0;
  long fd=__syscall4(257,-100,(long)path,1|64|512,0644);
  if(fd<0)return (uintptr_t)"{\"error\":\"kit.file_unopened\"}";
  U size=makeSaveZip();
  long written=__syscall3(1,fd,(long)saveZip,size);
  if(__syscall1(3,fd)!=0 || written!=size)
    return (uintptr_t)"{\"error\":\"kit.savedata.not_written\"}";
  didExport=1;
  return (uintptr_t)"{}";
}
