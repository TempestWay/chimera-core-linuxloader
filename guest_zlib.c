// Freestanding zlib bridge. The guest never supplies native callbacks.
#include <stddef.h>
#include "zlib.h"
typedef unsigned U;
typedef unsigned char B;
typedef struct {
  z_stream z;
  U owner,encode,used;
  _Alignas(16) B pool[600*1024];
} Slot;
static Slot slots[4];
static void *reserve(void *opaque,U items,U width){
  Slot *s=opaque;
  if(!width || items>(sizeof s->pool-s->used)/width)return 0;
  U n=items*width;
  B *p=s->pool+s->used;
  s->used+=(n+15)&~15u;
  for(U i=0;i<n;i++)p[i]=0;
  return p;
}
static void discard(void *opaque,void *p){(void)opaque;(void)p;}
int guestCodec(U owner,U op,U encode,U level,U window,U mem,U strategy,U *fields,B *src,B *dst){
  Slot *s=0;
  for(U i=0;i<4;i++){
    if(slots[i].owner==owner){s=slots+i;break;}
    if(!slots[i].owner&&!s)s=slots+i;
  }
  if(!s)return Z_MEM_ERROR;
  z_stream *z=&s->z;
  if(op==0){
    if(s->owner)return Z_STREAM_ERROR;
    *z=(z_stream){0};s->used=0;s->encode=encode;
    z->opaque=s;z->zalloc=reserve;z->zfree=discard;
    int rc=encode?deflateInit2(z,(int)level,8,(int)window,(int)mem,(int)strategy):inflateInit2(z,(int)window);
    if(rc==Z_OK){s->owner=owner;fields[7]=(U)(s-slots)+1;fields[2]=fields[5]=fields[6]=0;fields[12]=z->adler;}
    return rc;
  }
  if(s->owner!=owner||s->encode!=encode)return Z_STREAM_ERROR;
  if(op==2){
    int rc=encode?deflateEnd(z):inflateEnd(z);
    s->owner=0;fields[7]=0;return rc;
  }
  z->next_in=src;z->avail_in=fields[1];z->next_out=dst;z->avail_out=fields[4];
  int rc=encode?deflate(z,level):inflate(z,level);
  fields[0]+=fields[1]-z->avail_in;fields[1]=z->avail_in;fields[2]=z->total_in;
  fields[3]+=fields[4]-z->avail_out;fields[4]=z->avail_out;fields[5]=z->total_out;
  fields[11]=z->data_type;fields[12]=z->adler;
  z->next_in=z->next_out=0;
  return rc;
}
U guestChecksum(U crc,U seed,B *p,U len){
  return crc?crc32(seed,p,len):adler32(seed,p,len);
}
