static U sf, of, pf;
static U flags(U x, U bits) {
  U sign = 1u << (bits - 1);
  x &= sign | (sign - 1);
  sf = !!(x & sign);
  zf = !x;
  pf = !(0x6996 >> ((x ^ (x >> 4)) & 15) & 1);
  return x;
}
static U alu(U f, U x, U y, U bits) {
  U sign = 1u << (bits - 1), mask = sign | (sign - 1), v = 0, c = cf;
  x &= mask;
  y &= mask;
  cf = of = 0;
  switch (f) {
  case 0:
  case 2:
    v = x + y + (f == 2 && c);
    cf = v > mask || v < x || (v == x && f == 2 && c && y == mask);
    of = !!(~(x ^ y) & (x ^ v) & sign);
    break;
  case 1:
    v = x | y;
    break;
  case 3:
  case 5:
  case 7:
    v = x - y - (f == 3 && c);
    cf = x < y || (x == y && f == 3 && c);
    of = !!((x ^ y) & (x ^ v) & sign);
    break;
  case 4:
    v = x & y;
    break;
  case 6:
    v = x ^ y;
    break;
  }
  return flags(v, bits);
}
static int branch(U cc) {
  if((cc&14)==4)return zf^(cc&1);
  U test[] = {of, cf, zf, cf | zf, sf, pf, sf ^ of, zf | (sf ^ of)};
  return test[(cc >> 1) & 7] ^ (cc & 1);
}
static U ea(U m) {
  U k = m & 7, a = 0;
  if (k == 4) {
    U sib = byte(), index = (sib >> 3) & 7;
    k = sib & 7;
    if (index != 4)
      a = r[index] << (sib >> 6);
  }
  a += k == 5 && m < 64 ? imm() : r[k];
  if (m >> 6 == 1)
    a += disp();
  if (m >> 6 == 2)
    a += imm();
  return a;
}
static U readop(U m, U a, U bits) {
  U x = m < 192 ? get(a) : bits == 8 ? r[m & 3] >> ((m & 4) * 2) : r[m & 7];
  return bits == 32 ? x : x & ((1u << bits) - 1);
}
static void writeop(U m, U a, U bits, U x) {
  if (m < 192) {
    // A normal dword store needs just one bounds check. Keep byte
    // semantics at the very end of either guest region.
    if(bits==32 && (a-BASE<=sizeof image-7 || a-STACK<=sizeof stack-7)){
      put(a,x);
      return;
    }
    for (U i = 0; i < bits / 8; i++)
      *address(a + i) = x >> (8 * i);
    return;
  }
  U k = bits == 8 ? m & 3 : m & 7, shift = bits == 8 ? (m & 4) * 2 : 0,
    mask = bits == 32 ? ~0u : ((1u << bits) - 1) << shift;
  r[k] = (r[k] & ~mask) | ((x << shift) & mask);
}
static U literal(U bits) {
  if (bits == 8)
    return byte();
  if (bits == 16) {
    U v = get(ip) & 65535;
    ip += 2;
    return v;
  }
  return imm();
}
static void integer(U op, U size) {
  U bits = (op & 1) ? size : 8;
  if (op < 64 && (op & 7) >= 4) {
    U fn = op >> 3, x = alu(fn, r[0], literal(bits), bits);
    if (fn != 7)
      writeop(192, 0, bits, x);
    return;
  }
  U m = byte(), k = (m >> 3) & 7, a = m < 192 ? ea(m) : 0;
  if (op == 0x8d) {
    r[k] = a;
    return;
  }
  if (op == 0xc6 || op == 0xc7) {
    writeop(m, a, bits, literal(bits));
    return;
  }
  U x = readop(m, a, bits), y = readop(k + 192, 0, bits);
  if (op == 0x88 || op == 0x89) {
    writeop(m, a, bits, y);
    return;
  }
  if (op == 0x8a || op == 0x8b) {
    writeop(k + 192, 0, bits, x);
    return;
  }
  if (op == 0x84 || op == 0x85) {
    alu(4, x, y, bits);
    return;
  }
  if (op == 0x81 || op == 0x80 || op == 0x83) {
    y = op == 0x83 ? disp() : literal(bits);
    x = alu(k, x, y, bits);
    if (k != 7)
      writeop(m, a, bits, x);
    return;
  }
  U f = op >> 3, v = (op & 2) ? alu(f, y, x, bits) : alu(f, x, y, bits);
  if (f != 7)
    writeop(op & 2 ? k + 192 : m, a, bits, v);
}
// Packed integers used by the game's software MPEG decoder.
typedef union { uint64_t q; U d[2]; int16_t w[4]; } Packed;
static Packed mmx[8];
static int16_t clamp16(int x){return x>32767?32767:x< -32768?-32768:x;}
static int packedOp(U code){
  if(code==0x77)return 1;
  switch(code){
    case 0xc4:case 0x70:case 0x6f:case 0x7f:case 0x6b:
    case 0xfe:case 0xfd:case 0xed:case 0xf5:case 0xe5:case 0xeb:
    case 0x71:case 0x72:case 0xfa:case 0xe9:break;
    default:return 0;
  }
  U m=byte(),a=m<192?ea(m):0,k=m>>3&7,j=m&7;
  Packed x=mmx[k],y;
  if(code==0xc4){
    U value=readop(m,a,16);
    mmx[k].w[byte()&3]=value;
    return 1;
  }
  if(code==0x7f){
    if(m>=192)mmx[j]=x;
    else {put(a,x.d[0]);put(a+4,x.d[1]);}
    return 1;
  }
  if(m>=192)y=mmx[j];
  else {y.d[0]=get(a);y.d[1]=get(a+4);}
  if(code==0x71||code==0x72){
    if(m<192||k!=4){boot.error=2;return 1;}
    U n=byte();
    if(code==0x71)for(int i=0;i<4;i++)mmx[j].w[i]=y.w[i]>>(n>15?15:n);
    else for(int i=0;i<2;i++)mmx[j].d[i]=(int32_t)y.d[i]>>(n>31?31:n);
    return 1;
  }
  U sh=code==0x70?byte():0;
  for(int i=0;i<4;i++){
    int l=x.w[i],rgt=y.w[i];
    switch(code){
      case 0x6f:mmx[k].w[i]=rgt;break;
      case 0x70:mmx[k].w[i]=y.w[(sh>>(i*2))&3];break;
      case 0x6b:mmx[k].w[i]=clamp16((int32_t)(i<2?x.d[i]:y.d[i-2]));break;
      case 0xed:mmx[k].w[i]=clamp16(l+rgt);break;
      case 0xfd:mmx[k].w[i]=l+rgt;break;
      case 0xe9:mmx[k].w[i]=clamp16(l-rgt);break;
      case 0xe5:mmx[k].w[i]=(l*rgt)>>16;break;
      case 0xeb:mmx[k].w[i]=l|rgt;break;
      case 0xfe:if(i<2)mmx[k].d[i]=x.d[i]+y.d[i];break;
      case 0xfa:if(i<2)mmx[k].d[i]=x.d[i]-y.d[i];break;
      case 0xf5:if(!(i&1))mmx[k].d[i/2]=(U)(l*rgt)+(U)(x.w[i+1]*y.w[i+1]);break;
    }
  }
  return 1;
}
static double roundX87(double x,U control);
static U mxcsr=0x1f80;
static U rotateRight(U x,U width,U n){
  U shift=n%width;
  if(shift)x=(x>>shift)|(x<<(width-shift));
  cf=(x>>(width-1))&1;
  if(n==1)of=cf^((x>>(width-2))&1);
  return x;
}
static void extended(void) {
  U code = byte();
  if(code>=0xc8 && code<=0xcf){r[code&7]=__builtin_bswap32(r[code&7]);return;}
  if(code==0x18 || code==0x1f){
    U m=byte();if(m<192)ea(m);return;
  }
  if(packedOp(code))return;
  if (code >= 128 && code < 144) {
    U d = imm();
    if (branch(code))
      ip += d;
    return;
  }
  if (code == 0x31) {
    boot.tsc++;
    if(gunGame){
      // IzTimerInitialize uses a 2,992,610,000 Hz counter. Keep the
      // fractional ticks across frames and bound sub-frame interpolation.
      uint64_t hz=2992610000ull;
      // A tight polling loop can otherwise spend millions of instructions
      // waiting for vblank. Give repeated reads a 1 us minimum interval
      // while keeping the counter inside this frame's time budget.
      U elapsed=boot.steps-frameStartSteps;
      if(framePolls<49997000)framePolls+=3000;
      else polling=1;
      if(elapsed<framePolls)elapsed=framePolls;
      uint64_t ticks=(uint64_t)boot.frames*hz/60+
                     (uint64_t)elapsed*hz/3000000000ull;
      r[0]=(U)ticks;
      r[2]=(U)(ticks>>32);
    }else{
      r[0]=boot.steps*30;
      r[2]=0;
    }
    return;
  }
  U m = byte(), a = m < 192 ? ea(m) : 0, k = (m >> 3) & 7;
  if(code==0x2a){
    U j=m&7;
    scalar[k]=bits((float)(int32_t)(m<192?get(a):mmx[j].d[0]));
    lanes[k][0]=bits((float)(int32_t)(m<192?get(a+4):mmx[j].d[1]));
    return;
  }
  if(code==0x2c || code==0x2d){
    U j=m&7;
    for(U i=0;i<2;i++){
      double x=fl(m<192?get(a+4*i):i?lanes[j][0]:scalar[j]);
      x=roundX87(x,code==0x2c?0xc00:mxcsr>>3);
      mmx[k].d[i]=x>=-0x1p31 && x<0x1p31?(U)(int32_t)x:0x80000000u;
    }
    return;
  }
  if(code==0xbc || code==0xbd){
    U value=m>=192?r[m&7]:get(a);
    zf=!value;
    if(value)r[k]=code==0xbc?__builtin_ctz(value):31-__builtin_clz(value);
    return;
  }
  if(code==0x50 && m>=192){
    U j=m&7;
    r[k]=(scalar[j]>>31)|((lanes[j][0]>>31)<<1)|((lanes[j][1]>>31)<<2)|((lanes[j][2]>>31)<<3);
    return;
  }
  if(code==0x5a){
    U j=m&7;
    typedef union {double d;U u[2];} Real;
    Real x={.d=fl(m<192?get(a):scalar[j])};
    Real y={.d=fl(m<192?get(a+4):lanes[j][0])};
    scalar[k]=x.u[0];lanes[k][0]=x.u[1];lanes[k][1]=y.u[0];lanes[k][2]=y.u[1];
    return;
  }
  if(code==0x58||code==0x59||code==0x5c||code==0x5d||code==0x5e||code==0x5f||
     code==0x51||code==0x52||code==0x53||code==0xc6||code==0x14||code==0x15||
     code==0x12||code==0x13||code==0x16||code==0x17||code==0x2b){
    U j=m&7, x[4]={scalar[k],lanes[k][0],lanes[k][1],lanes[k][2]};
    U y[4]={scalar[j],lanes[j][0],lanes[j][1],lanes[j][2]};
    if(code==0x13||code==0x17||code==0x2b){
      if(m>=192){boot.error=2;return;}
      for(U i=0;i<(code==0x2b?4:2);i++)put(a+i*4,x[i+(code==0x17?2:0)]);
      return;
    }
    if(m<192)for(U i=0;i<(code==0x12||code==0x16?2:4);i++)y[i]=get(a+4*i);
    U mask=code==0xc6?byte():0;
    for(U i=0;i<4;i++){
      U *d=i?&lanes[k][i-1]:&scalar[k];
      float l=fl(x[i]),rgt=fl(y[i]);
      switch(code){
      case 0x12:if(i<2)*d=y[i+(m>=192?2:0)];break;
      case 0x16:if(i>=2)*d=y[i-2];break;
      case 0x14:case 0x15:*d=(i&1?y:x)[i/2+(code==0x15?2:0)];break;
      case 0xc6:*d=(i<2?x:y)[(mask>>(i*2))&3];break;
      case 0x51:*d=bits(__builtin_sqrtf(rgt));break;
      case 0x52:*d=bits(1.0f/__builtin_sqrtf(rgt));break;
      case 0x53:*d=bits(1.0f/rgt);break;
      case 0x58:*d=bits(l+rgt);break;
      case 0x59:*d=bits(l*rgt);break;
      case 0x5c:*d=bits(l-rgt);break;
      case 0x5d:*d=l<rgt?x[i]:y[i];break;
      case 0x5e:*d=bits(l/rgt);break;
      case 0x5f:*d=l>rgt?x[i]:y[i];break;
      }
    }
    return;
  }
  if(code==0xae && m<192){
    if(k==0){
      for(U i=0;i<512;i+=4)put(a+i,0);
      put(a,cw|(sw<<16));put(a+24,mxcsr);put(a+28,0xffff);
      for(U j=0;j<8;j++){
        put(a+160+16*j,scalar[j]);
        for(U l=0;l<3;l++)put(a+164+16*j+4*l,lanes[j][l]);
      }
    }else if(k==2)mxcsr=get(a);
    else if(k==3)put(a,mxcsr);
    else boot.error=2;
    return;
  }
  if (code == 0x28 || code == 0x29 || code == 0x10 || code == 0x11 ||
      code == 0x55 || code == 0x57 || code == 0x54 || code == 0x56) {
    for (U i = 0; i < 4; i++) {
      U *dst = i ? &lanes[k][i - 1] : &scalar[k],
        *src = i ? &lanes[m & 7][i - 1] : &scalar[m & 7],
        v = m < 192 ? get(a + 4 * i) : *src;
      if (code == 0x29 || code == 0x11) {
        if (m < 192)
          put(a + 4 * i, *dst);
        else
          *src = *dst;
      } else if (code == 0x55)
        *dst = ~*dst & v;
      else if (code == 0x57)
        *dst ^= v;
      else if (code == 0x54)
        *dst &= v;
      else if (code == 0x56)
        *dst |= v;
      else
        *dst = v;
    }
    return;
  }
  if (code == 0x2e || code == 0x2f) {
    float x = fl(scalar[k]), y = fl(m < 192 ? get(a) : scalar[m & 7]);
    pf = x != x || y != y;
    cf = pf || x < y;
    zf = pf || x == y;
    sf = of = 0;
    return;
  }
  if (code == 0xab || code == 0xa3 || code == 0xb3) {
    if (m < 192)
      a += ((int32_t)r[k] >> 5) * 4;
    U v = readop(m, a, 32), bit = 1u << (r[k] & 31);
    cf = !!(v & bit);
    if (code != 0xa3)
      writeop(m, a, 32, code == 0xab ? v | bit : v & ~bit);
    return;
  }
  if (code == 0xc1) {
    U old = readop(m, a, 32);
    writeop(m, a, 32, alu(0, old, r[k], 32));
    r[k] = old;
    return;
  }
  if (code == 0xa4 || code == 0xac || code == 0xa5 || code == 0xad) {
    U n = (code & 1 ? r[1] : byte()) & 31, x = readop(m, a, 32);
    if (n) {
      cf = code & 8 ? (x >> (n - 1)) & 1 : (x >> (32 - n)) & 1;
      writeop(m, a, 32,
              flags(code & 8 ? (x >> n) | (r[k] << (32 - n))
                             : (x << n) | (r[k] >> (32 - n)),
                    32));
    }
    return;
  }
  if (code >= 144 && code < 160)
    writeop(m, a, 8, branch(code));
  else if (code >= 64 && code < 80) {
    if (branch(code))
      r[k] = readop(m, a, 32);
  } else if (code == 0xaf)
    r[k] *= readop(m, a, 32);
  else if (code == 0xb6 || code == 0xbe || code == 0xb7 || code == 0xbf) {
    U x = readop(m, a, code & 1 ? 16 : 8);
    r[k] = code == 0xbe ? (U)(int8_t)x : code == 0xbf ? (U)(int16_t)x : x;
  } else
    boot.error = 2;
}
