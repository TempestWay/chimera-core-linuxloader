// Address-ordered extents kept in the core state, outside guest-writable RAM.
// Strings and other permanent objects may still leave gaps between extents.
typedef struct { U addr, capacity, used; } Extent;
// Rambo and the Jungle games create hundreds of thousands of small UI objects. Keep indices stable
// and reuse equal-sized allocations without shifting the entire extent table.
enum { RAMBO_BLOCKS=4194304, BIN_COUNT=4096 };
static Extent blocks[RAMBO_BLOCKS];
static U bins[BIN_COUNT],freeNext[RAMBO_BLOCKS];
static U sizeBin(U cap){return (cap>>4)%BIN_COUNT;}
static U blockCount,firstFree;
static U findBlock(U ptr){
  U lo=0,hi=blockCount;
  while(lo<hi){
    U mid=lo+(hi-lo)/2;
    if(blocks[mid].addr<ptr)lo=mid+1;else hi=mid;
  }
  return lo;
}
static void joinBlocks(U i){
  blocks[i].capacity+=blocks[i+1].capacity;
  blockCount--;
  for(U j=i+1;j<blockCount;j++)blocks[j]=blocks[j+1];
}
static void releaseBlock(U ptr){
  if(!ptr)return;
  U i=findBlock(ptr);
  if(i==blockCount||blocks[i].addr!=ptr||!blocks[i].used)return;
  blocks[i].used=0;
  if(PAD_GAME || rambo || shooter==LGJ || shooter==LGJSP){
    U bin=sizeBin(blocks[i].capacity);
    freeNext[i]=bins[bin];bins[bin]=i+1;
    return;
  }
  if(i+1<blockCount&&!blocks[i+1].used&&
     ptr+blocks[i].capacity==blocks[i+1].addr)joinBlocks(i);
  if(i&&!blocks[i-1].used&&blocks[i-1].addr+blocks[i-1].capacity==ptr)
    joinBlocks(--i);
  if(i<firstFree)firstFree=i;
}
static U allocateBlock(U len){
  if(len>sizeof image)goto exhausted;
  U align=ghost?31u:15u;
  U cap=((len?len:1)+align)&~align;
  if(PAD_GAME || rambo || shooter==LGJ || shooter==LGJSP){
    U bin=sizeBin(cap),prev=0;
    for(U link=bins[bin];link && link<=blockCount;){
      Extent *e=blocks+link-1;
      U next=freeNext[link-1];
      if(e->used || next>blockCount)goto exhausted;
      if(e->capacity==cap){
        if(prev)freeNext[prev-1]=next;else bins[bin]=next;
        e->used=len?len:1;
        memset(image+(e->addr-BASE),0,cap);
        boot.reused++;
        return e->addr;
      }
      prev=link;link=next;
    }
    U start=(heap+align)&~align;
    if(start-BASE>sizeof image-cap || blockCount>=RAMBO_BLOCKS)goto exhausted;
    blocks[blockCount++]=(Extent){start,cap,len?len:1};
    heap=start+cap;
    return start;
  }
  U i=firstFree;
  while(i<blockCount&&(blocks[i].used||blocks[i].capacity<cap))i++;
  if(i==blockCount){
    U start=(heap+align)&~align;
    if(start-BASE>sizeof image-cap||blockCount>=131072)goto exhausted;
    blocks[blockCount++]=(Extent){start,cap,0};
    heap=start+cap;
  }else{
    boot.reused++;
    if(blocks[i].capacity>cap && blockCount<131072){
      for(U j=blockCount;j>i+1;j--)blocks[j]=blocks[j-1];
      blockCount++;
      blocks[i+1]=(Extent){blocks[i].addr+cap,blocks[i].capacity-cap,0};
      blocks[i].capacity=cap;
    }
    memset(image+(blocks[i].addr-BASE),0,cap);
  }
  blocks[i].used=len?len:1;
  while(firstFree<blockCount&&blocks[firstFree].used)firstFree++;
  return blocks[i].addr;
exhausted:
  boot.error=1;
  boot.fault=heap;
  return 0;
}
