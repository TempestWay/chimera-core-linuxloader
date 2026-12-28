// In-memory seven-byte request and 22-byte response used by both
// Special cabinets. Follow LinuxLoader rideBoard.c with motion off.
enum { RIDE=87 };
static U rideCommand=10,rideSeat,belts,ridePos;
static B ridePacket[22];
static U rideIO(int write,U ptr,U size){
  if(!glSpan(ptr,size))return ~0u;
  if(write){
    if(size!=7)return size;
    B *p=address(ptr);
    U sum=0;for(U i=1;i<6;i++)sum^=p[i];
    if(sum!=p[6])return size;
    U c=p[1],s=p[2];
    if(c!=3)rideCommand=c==2?3:c==4||c==25?5:c==6?8:c==8?10:c;
    if(c==3 || c==13)belts=0;
    if(c==10)belts^=48;
    if(s==1)rideSeat=1;
    else if((s&15)==1 && s<=97)rideSeat=2*(s>>4)-1;
    ridePos=0;
    return size;
  }
  if(!ridePos){
    ridePacket[0]=0xc0;ridePacket[2]=rideCommand;ridePacket[3]=rideSeat;
    ridePacket[5]=belts;ridePacket[6]=128;
    ridePacket[21]=rideCommand^rideSeat^belts^128;
  }
  if(size>22-ridePos)size=22-ridePos;
  memcpy(address(ptr),ridePacket+ridePos,size);
  ridePos=(ridePos+size)%22;
  return size;
}
