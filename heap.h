// Address-ordered extents kept in the core state, outside guest-writable RAM.
// Strings and other permanent objects may still leave gaps between extents.
typedef struct { U addr, capacity, used; } Extent;
static Extent blocks[131072];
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
  if(i+1<blockCount&&!blocks[i+1].used&&
     ptr+blocks[i].capacity==blocks[i+1].addr)joinBlocks(i);
  if(i&&!blocks[i-1].used&&blocks[i-1].addr+blocks[i-1].capacity==ptr)
    joinBlocks(--i);
  if(i<firstFree)firstFree=i;
}
static U allocateBlock(U len){
  if(len>sizeof image)goto exhausted;
  U cap=((len?len:1)+15)&~15u;
  U i=firstFree;
  while(i<blockCount&&(blocks[i].used||blocks[i].capacity<cap))i++;
  if(i==blockCount){
    U start=(heap+15)&~15u;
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
