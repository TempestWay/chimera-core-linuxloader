enum { PCI = 0x71000000, LBB = 42, I2C = 43 };
static U ports[0x600] = {[0x538] = 0xf9c};
enum { SRAM_BYTES=180224, JUNGLE_SRAM_BYTES=262144 };
static U sramBytes(void){
  return shooter==LGJ || shooter==LGJSP || PAD_GAME ? JUNGLE_SRAM_BYTES : SRAM_BYTES;
}
static U eepromBytes(void){return shooter>=VF5 && shooter<=VF5R?8192:4352;}
static B nv[8192 + JUNGLE_SRAM_BYTES + 1], shared[524288],
    pci[256] = {[64] = 1, [65] = 4, [88] = 1, [89] = 5};
static U pending, cursor, latch;
// Jennifer interleaves the serial number and JVS transactions. Keep the
// command IDs independent so reading one cannot consume the other.
static U orRequests[3];
static U orSlot(U cmd){
  return (cmd&4095)==0x120?0:(cmd&4095)==0x210?1:2;
}
static int pathIs(U a, const char *path) {
  for (U i = 0;; i++) {
    if (*address(a + i) != (B)path[i])
      return 0;
    if (!path[i])
      return 1;
  }
}
#include "jvs.h"
static int device(U fd, U cmd, U p) {
  if (fd == I2C) {
    if (cmd == 0x705)
      put(p, 0x08560000);
    else if (cmd == 0x720) {
      U buf = get(p + 8), kind = get(p + 4);
      if (kind == 1 && latch < eepromBytes())
        *address(buf) = nv[latch++];
      else if (kind == 2 || kind == 3) {
        latch = 256u * (*address(p + 1)) + *address(buf);
        if (latch >= eepromBytes())
          return 0;
        if (kind == 3)
          nv[latch++] = *address(buf + 1);
      } else
        return 0;
    } else if (cmd != 0x703 && cmd != 0x1261)
      return 0;
    return 1;
  }
  if (fd != LBB)
    return 0;
  switch (cmd) {
  case 0x601:
  case 0x600: {
    U mem = get(p + (cmd == 0x601 ? 0 : 4)),
      off = get(p + (cmd == 0x601 ? 4 : 0)), n = get(p + 8);
    if (off > sramBytes() || n > sramBytes() - off)
      return 0;
    for (U i = 0; i < n; i++) {
      B *v = nv + eepromBytes() + off + i;
      if (cmd == 0x601)
        *address(mem + i) = *v;
      else
        *v = *address(mem + i);
    }
    break;
  }
  case 0x8004bc02:
  case 0x101:
    put(p, 0);
    break;
  case 0x100: {
    U dst = get(p + 4);
    pending = get(p);
    boot.reqs++;
    boot.board = pending;
    if(shooter==OR2){
      U slot=orSlot(pending);
      orRequests[slot]=pending;
      boot.controls[6][slot]++;
      boot.controls[6][slot+3]=boot.frames;
      put(p,pending|0xf0000000);
    }
    if ((pending & 4095) == 0x210)
      break;
    if ((pending & 4095) == 0x220)
      return jvs(p);
    if ((pending & 4095) != 0x120 || dst > sizeof shared - 128)
      return 0;
    const char *serial=gunGame?"FE11-X018012022X":"ABC0-00000000001";
    for (U i = 0; i < 17; i++)
      shared[dst + 96 + i] = serial[i];
    break;
  }
  case 0x201:
    boot.recvs++;
    if(shooter==OR2){
      U tag=get(p),slot=orSlot(tag);
      boot.controls[7][6]=tag;
      if(orRequests[slot] && (orRequests[slot]&4095)==(tag&4095))pending=orRequests[slot];
      if(pending)orRequests[orSlot(pending)]=0;
    }
    if (!pending)
      return 0;
    for (U i = 0; i < 8; i++)
      put(p + 4 * i, i == 0 ? pending : i == 1);
    if ((pending & 4095) == 0x210)
      put(p + 8, sense);
    if ((pending & 4095) == 0x220) {
      put(p + 8, reply);
      put(p + 12, replySize);
    }
    if(shooter==OR2){
      put(p,pending|0xf0000000);
      pending=orRequests[2]?orRequests[2]:orRequests[1]?orRequests[1]:orRequests[0];
    }else pending=0;
    break;
  case 0x400:
    if (p > sizeof shared)
      return 0;
    cursor = p;
    break;
  case 0x300:
    break;
  default:
    return 0;
  }
  return 1;
}
