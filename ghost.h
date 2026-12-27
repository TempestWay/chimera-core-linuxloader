// Fixed i386 layout for the two original libraries in the supported archive.
// Relocations use guest addresses and the interpreter's import dispatch only.
enum { SO_BASE=0xaf00000, RNA_BASE=0xafe0000 };
typedef struct {
  const char *path;
  U base,crc,size,first,second,total,sym,str,count,rel,end;
} GhostLib;
static const GhostLib libraries[]={
  {"vsg_l/snd_util.so",SO_BASE,0x7e2568cb,691147,0x8ac2c,0xdd4,0xd4c80,
    0x4764,0xe134,2461,0x194b0,0x2b0f0},
  {"vsg_l/librnalindbergh_jr.so",RNA_BASE,0x1e58076f,35873,0x66c8,0x218,0x11760,
    0x42c,0xbdc,123,0x13bc,0x161c}
};
static U guestLibLoaded;
static U guestSoundSymbol(U name){
  for(U j=0;j<2;j++){
    const GhostLib *l=libraries+j;
    for(U i=1;i<l->count;i++){
      U sym=l->base+l->sym+i*16;
      if(get(sym+4) && pathIs(name,(const char*)address(l->base+l->str+get(sym))))
        return l->base+get(sym+4);
    }
  }
  return 0;
}
static int loadGhostSound(void){
  if(guestLibLoaded)return 1;
  for(U j=0;j<2;j++){
    const GhostLib *l=libraries+j;
    U id=lookupEntry(l->path);
    if(!id || entries[id-1].size!=l->size || entries[id-1].crc!=l->crc)return 0;
    B *p=address(l->base);
    if(!readEntry(id,0,p,l->first) || !readEntry(id,l->first,p+l->first+4096,l->second))return 0;
  }
  for(U j=0;j<2;j++){
    const GhostLib *l=libraries+j;
    U base=l->base;
    for(U off=l->rel;off<l->end;off+=8){
      U loc=base+get(base+off),info=get(base+off+4),type=info&255;
      if(loc-base>l->total-4 || (info>>8)>=l->count)return 0;
      U sym=base+l->sym+(info>>8)*16;
      if(type==8){put(loc,get(loc)+base);continue;}
      U value=get(sym+4),name=base+l->str+get(sym);
      if(value)value+=base;
      else if(type!=6){
        value=guestSoundSymbol(name);
        if(!value){
          if(glCount>=2048)return 0;
          for(U k=0;k<79;k++)if(!(glNames[glCount][k]=*address(name+k)))break;
          value=PROC_BASE+glCount++;
        }
      }
      if(type==1 || type==2)value+=get(loc)-(type==2?loc:0);
      else if(type!=6 && type!=7)return 0;
      put(loc,value);
    }
  }
  return guestLibLoaded=1;
}
