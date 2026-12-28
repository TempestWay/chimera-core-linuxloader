// ZIP32 and single-disk ZIP64 with 32-bit member lengths, read-only. Never pass a path supplied by the archive to the host.
void *memcpy(void *d,const void *s,size_t size) {
  B *dst=d; const B *src=s;
  for(size_t i=0;i<size;i++) dst[i]=src[i];
  return d;
}
#include "build/inflate.inc"
enum { MAX_ENTRIES=16384, MAX_ENTRY=480<<20 };
typedef struct { char path[128]; uint64_t off; U packed,size,crc,method; } Entry;
static KEEP Entry entries[MAX_ENTRIES];
static KEEP U entryCount, tableCRC[256];
static KEEP uint64_t directoryStart;
static KEEP B zipDirectory[2<<20], compressedChunk[65536], unpacked[MAX_ENTRY];
static KEEP tinfl_decompressor decoder;
static U half(const B *p){return p[0]|((U)p[1]<<8);}
static uint64_t zip64(const B *p){return word(p)|((uint64_t)word(p+4)<<32);}
static int readAt(long fd,uint64_t pos,void *dst,U size) {
  return __syscall3(8,fd,pos,0)==pos && __syscall3(0,fd,(long)dst,size)==size;
}
static int scanZip(long fd) {
  long len=__syscall3(8,fd,0,2);
  if(len<22) return 0;
  U tail=len>65557 ? 65557 : len;
  if(!readAt(fd,len-tail,zipDirectory,tail))return 0;
  int i=tail-22;
  for(;i>=0;i--)
    if(word(zipDirectory+i)==0x06054b50 && i+22+half(zipDirectory+i+20)==tail)break;
  if(i<0)return 0;
  const B *end=zipDirectory+i;
  entryCount=half(end+10);
  directoryStart=word(end+16);
  U size=word(end+12);
  uint64_t limit=len-tail+i;
  if(directoryStart==0xffffffffu){
    B record[56];
    if(i<20 || word(end-20)!=0x07064b50 || word(end-16) || word(end-4)!=1)return 0;
    uint64_t at=zip64(end-12);
    if(at>limit-20 || limit-20-at<56 || !readAt(fd,at,record,56) ||
       word(record)!=0x06064b50 || word(record+16) || word(record+20) ||
       zip64(record+24)!=entryCount || zip64(record+32)!=entryCount ||
       zip64(record+40)!=size)return 0;
    directoryStart=zip64(record+48);limit=at;
  }
  if(!entryCount || entryCount>MAX_ENTRIES || word(end+4) ||
     half(end+8)!=entryCount || size>sizeof zipDirectory ||
     directoryStart>limit || size>limit-directoryStart ||
     !readAt(fd,directoryStart,zipDirectory,size))return 0;
  U pos=0;
  for(U j=0;j<entryCount;j++){
    if(pos>size || size-pos<46)return 0;
    const B *h=zipDirectory+pos;
    U n=half(h+28), span=46+n+half(h+30)+half(h+32);
    if(word(h)!=0x02014b50 || !n || n>=sizeof entries[j].path ||
       span>size-pos || (half(h+8)&1) || half(h+34))return 0;
    Entry *e=entries+j;
    for(U k=0;k<n;k++){
      if(!h[46+k])return 0;
      e->path[k]=h[46+k];
    }
    e->path[n]=0;
    e->off=word(h+42); e->packed=word(h+20); e->size=word(h+24);
    if(e->off==0xffffffffu){
      const B *x=h+46+n;U left=half(h+30);
      while(left>=4){
        U bytes=half(x+2);
        if(bytes>left-4)return 0;
        if(half(x)==1){
          if(bytes<8)return 0;
          e->off=zip64(x+4);break;
        }
        x+=bytes+4;left-=bytes+4;
      }
    }
    e->crc=word(h+16); e->method=half(h+10);
    if((e->method!=8 && e->method!=0) || (e->size>MAX_ENTRY && !(shooter==VF5R && same(e->path,"rom/vf5r_rom.bin") && e->size==2936012800u)) ||
       e->off>directoryStart || (uint64_t)e->packed+30>directoryStart-e->off)return 0;
    pos+=span;
  }
  for(U j=0;j<256;j++){
    U x=j;
    for(int bit=0;bit<8;bit++)x=(x>>1)^((0-(x&1))&0xedb88320u);
    tableCRC[j]=x;
  }
  return pos==size;
}
static U lookupEntry(const char *path) {
  for(U i=0;i<entryCount;i++)
    if(same(entries[i].path,path))return i+1;
  return 0;
}
static int decodeEntry(long fd,const Entry *e,B *dst) {
  B h[30];
  if(!readAt(fd,e->off,h,30) || word(h)!=0x04034b50 ||
     half(h+8)!=e->method || (half(h+6)&1))return 0;
  uint64_t pos=(uint64_t)e->off+30+half(h+26)+half(h+28);
  if(pos+e->packed>directoryStart)return 0;
  if(e->method==0){
    if(e->packed!=e->size || !readAt(fd,pos,dst,e->size))return 0;
  }else{
    tinfl_init(&decoder);
    U left=e->packed,used=0;
    for(;;){
      size_t count=left>sizeof compressedChunk?sizeof compressedChunk:left;
      size_t room=e->size-used;
      if(!count || !readAt(fd,pos,compressedChunk,count))return 0;
      U flags=TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF;
      if(left>count)flags|=TINFL_FLAG_HAS_MORE_INPUT;
      tinfl_status status=tinfl_decompress(&decoder,compressedChunk,&count,
                                          dst,dst+used,&room,flags);
      used+=room; pos+=count; left-=count;
      if(status==TINFL_STATUS_DONE){
        if(left || used!=e->size)return 0;
        break;
      }
      if(status!=TINFL_STATUS_NEEDS_MORE_INPUT || !count)return 0;
    }
  }
  U crc=~0u;
  for(U i=0;i<e->size;i++)crc=tableCRC[(crc^dst[i])&255]^(crc>>8);
  return ~crc==e->crc;
}
// Keep the audio banks and a movie together when they fit. Alternating
// reads must not reinflate the entire archive member for every packet.
// A large Deflate stream uses a 32 KiB sliding dictionary. Restart on
// backwards seeks. Only the requested range is copied into guest memory.
static KEEP tinfl_decompressor largeDecoder;
static KEEP B ring[32768];
static KEEP U streamedId,streamPos,packedPos,streamCrc;
static int readLarge(U id,const Entry *e,U offset,B *dst,U bytes){
  long fd=__syscall2(2,(long)"rom",0);
  if(fd<0)return 0;
  B h[30];int ok=0;
  if(!readAt(fd,e->off,h,30) || word(h)!=0x04034b50 || half(h+8)!=8 || (half(h+6)&1))goto done;
  uint64_t base=e->off+30+half(h+26)+half(h+28);
  if(base+e->packed>directoryStart)goto done;
  if(id!=streamedId || (streamPos>offset && streamPos-offset>sizeof ring)){
    tinfl_init(&largeDecoder);streamedId=id;streamPos=packedPos=0;streamCrc=~0u;
  }
  while(bytes){
    if(offset<streamPos){
      U pos=offset%sizeof ring,n=sizeof ring-pos;
      if(n>streamPos-offset)n=streamPos-offset;
      if(n>bytes)n=bytes;
      memcpy(dst,ring+pos,n);offset+=n;dst+=n;bytes-=n;continue;
    }
    U start=streamPos%sizeof ring;
    size_t count=e->packed-packedPos,room=sizeof ring-start;
    if(count>sizeof compressedChunk)count=sizeof compressedChunk;
    if(!count || !readAt(fd,base+packedPos,compressedChunk,count))goto done;
    U flags=packedPos+count<e->packed?TINFL_FLAG_HAS_MORE_INPUT:0;
    tinfl_status st=tinfl_decompress(&largeDecoder,compressedChunk,&count,ring,ring+start,&room,flags);
    if(room>e->size-streamPos || (!room && !count))goto done;
    for(U i=0;i<room;i++)streamCrc=tableCRC[(streamCrc^ring[start+i])&255]^(streamCrc>>8);
    streamPos+=room;packedPos+=count;
    if(st==TINFL_STATUS_DONE){
      if(streamPos!=e->size || packedPos!=e->packed || ~streamCrc!=e->crc)goto done;
    }else if(st==TINFL_STATUS_NEEDS_MORE_INPUT){
      if(!flags)goto done;
    }else if(st!=TINFL_STATUS_HAS_MORE_OUTPUT || room+start!=sizeof ring)goto done;
  }
  ok=1;
done:
  if(!ok)streamedId=0;
  __syscall1(3,fd);return ok;
}
static KEEP U cachedEntry[3];
static int readEntry(U id,U offset,B *dst,U bytes){
  if(!id || id>entryCount)return 0;
  const Entry *e=entries+id-1;
  if(offset>e->size || bytes>e->size-offset)return 0;
  if(e->size>MAX_ENTRY)return readLarge(id,e,offset,dst,bytes);
  U slot=0,base=0;
  const U offsets[]={0,(rambo?108u:52u)<<20,(rambo?74u:40u)<<20};
  if(gunGame){
    if(same(e->path,"fs/bgm/bgm.afs") && e->size<=sizeof unpacked-offsets[1])slot=1;
    if(same(e->path,"fs/bgm/voice.afs") && e->size<=offsets[1]-offsets[2])slot=2;
    // Keep the ADX stream resident while scene assets are read in chunks.
    if(ghost && e->size<=sizeof unpacked-offsets[1]){
      const char *key="vsg_l/media/adx/";
      U k=0;
      while(key[k] && key[k]==e->path[k])k++;
      if(!key[k])slot=1;
    }
    base=offsets[slot];
  }
  if(id!=cachedEntry[slot]){
    long fd=__syscall2(2,(long)"rom",0);
    if(fd<0)return 0;
    int full=offset==0 && bytes==e->size;
    if(!full){
      for(U i=0;i<3;i++)if(cachedEntry[i] && offsets[i]<base+e->size &&
           base<offsets[i]+entries[cachedEntry[i]-1].size)cachedEntry[i]=0;
    }
    int ok=decodeEntry(fd,e,full?dst:unpacked+base);
    __syscall1(3,fd);
    if(!ok || full)return ok;
    cachedEntry[slot]=id;
  }
  memcpy(dst,unpacked+base+offset,bytes);
  return 1;
}
