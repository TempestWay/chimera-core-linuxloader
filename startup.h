// Restricted i386 interpreter. Never execute guest bytes as host code.
static U r[8], ip, zf, cf;
static U scalar[8], lanes[8][3];
static float fl(U x) {
  union {
    U u;
    float f;
  } v = {x};
  return v.f;
}
static U bits(float x) {
  union {
    float f;
    U u;
  } v = {x};
  return v.u;
}
static U cw = 0x37f,sw;
static double fp[8];
static U top;
static U heap = 0x0a100000;
#define sp r[4]
#define bp r[5]
static void push(U x) {
  sp -= 4;
  put(sp, x);
}
static U pop(void) {
  U x = get(sp);
  sp += 4;
  return x;
}
static U byte(void) { return *address(ip++); }
static U imm(void) {
  U x = get(ip);
  ip += 4;
  return x;
}
static U disp(void) { return (U)(int8_t)byte(); }
#include "cpu.h"
#include "sse2.h"
#include "heap.h"
static int prefix(const char *a,const char *b);
#include "gl.h"
#include "math32.h"
#include "runtime.h"
static U idFlag;
static struct {U base,count,stride,ctor,allocation,release,source;} vecStack[16];
static U vecDepth;
static void nextCtor(void){
  U i=vecDepth-1;
  if(!vecStack[i].count){
    releaseBlock(vecStack[i].release);
    if(vecStack[i].allocation)r[0]=vecStack[i].allocation;
    vecDepth--;
    ip=pop();
    return;
  }
  if(vecStack[i].source){
    push(vecStack[i].source);
    vecStack[i].source+=vecStack[i].stride;
  }
  push(vecStack[i].base);
  push(0xffffffa8);
  vecStack[i].base+=vecStack[i].stride;
  vecStack[i].count--;
  ip=vecStack[i].ctor;
}
static void imported(U slot) {
  if(slot-PROC_BASE<glCount){
    memcpy(boot.symbol,glNames[slot-PROC_BASE],sizeof boot.symbol);
  }else if (!resolve(slot)) {
    boot.error = 3;
    return;
  }
  if(shooter==HOTDEX){
    if(same(boot.symbol,"__cxa_vec_new2"))boot.symbol[13]=0;
    if(same(boot.symbol,"__cxa_vec_delete2"))boot.symbol[16]=0;
  }
  boot.ret = get(sp);
  for (int j = 0; j < 5; j++)
    boot.args[j] = get(sp + 4 + 4 * j);
  if(gunGame && boot.symbol[0]=='g' && boot.symbol[1]=='l' &&
     boot.symbol[2]!='X' && boot.symbol[2]!='u'){
    U result=0;
    if(fastGL(boot.symbol,&result)){
      r[0]=result;ip=pop();return;
    }
  }
  if (same(boot.symbol, "__libc_start_main")) {
    boot.main = get(sp + 4);
    boot.init = get(sp + 16);
    push(0xfffffff0);
    ip = boot.init;
  } else if (same(boot.symbol,"__cxa_vec_cctor")||same(boot.symbol,"__cxa_vec_ctor")||same(boot.symbol,"__cxa_vec_new")||
             same(boot.symbol,"__cxa_vec_dtor")||same(boot.symbol,"__cxa_vec_delete")){
    if(vecDepth==16){boot.error=4;return;}
    U i=vecDepth++;
    vecStack[i].base=boot.args[0];
    vecStack[i].count=boot.args[3]?boot.args[1]:0;
    vecStack[i].stride=boot.args[2];
    vecStack[i].ctor=boot.args[3];
    vecStack[i].allocation=vecStack[i].release=vecStack[i].source=0;
    if(same(boot.symbol,"__cxa_vec_cctor")){
      vecStack[i].source=boot.args[1];
      vecStack[i].count=boot.args[4]?boot.args[2]:0;
      vecStack[i].stride=boot.args[3];
      vecStack[i].ctor=boot.args[4];
      if(!vecStack[i].source && vecStack[i].count){boot.error=1;return;}
    }
    if(same(boot.symbol,"__cxa_vec_delete")||same(boot.symbol,"__cxa_vec_dtor")){
      U ptr=boot.args[0],n=boot.args[1],stride=boot.args[2];
      if(same(boot.symbol,"__cxa_vec_delete")){
        if(!ptr){vecDepth--;ip=pop();return;}
        vecStack[i].release=ptr-stride;
        stride=boot.args[1];
        n=boot.args[2]>=4?get(ptr-4):0;
      }
      if((uint64_t)n*stride>sizeof image){boot.error=1;return;}
      vecStack[i].base=ptr+(n?n-1:0)*stride;
      vecStack[i].stride=0u-stride;
      vecStack[i].count=boot.args[3]?n:0;
    }else if(same(boot.symbol,"__cxa_vec_new")){
      U count=boot.args[0],stride=boot.args[1],pad=boot.args[2];
      uint64_t len=(uint64_t)count*stride+pad;
      if(len>sizeof image || (pad && pad<4)){boot.error=1;return;}
      U ptr=allocateBlock(len);
      if(!ptr){boot.error=1;return;}
      if(pad)put(ptr+pad-4,count);
      vecStack[i].base=vecStack[i].allocation=ptr+pad;
      vecStack[i].count=boot.args[3]?count:0;
      vecStack[i].stride=stride;
    }
    nextCtor();
  } else if (same(boot.symbol, "_ZNSt8ios_base4InitC1Ev")) {
    // No host iostreams are attached to the guest.
    ip = pop();
  } else if (same(boot.symbol, "_ZNSsC1EPKcRKSaIcE")) {
    // GNU i386 COW string: length, capacity, reference count, bytes.
    U dst = get(sp + 4), src = get(sp + 8), n = 0;
    while (n < 65536 && *address(src + n))
      n++;
    if (n == 65536 || heap + 16 + n > BASE + sizeof image) {
      boot.error = 1;
      return;
    }
    put(heap, n);
    put(heap + 4, n);
    put(heap + 8, 0);
    for (U i = 0; i <= n; i++)
      *address(heap + 12 + i) = *address(src + i);
    put(dst, heap + 12);
    heap += (n + 16) & ~3u;
    ip = pop();
  } else if (same(boot.symbol,
                  "_ZNSt24__default_alloc_templateILb1ELi0EE8allocateEj") ||
             same(boot.symbol, "_Znwj")) {
    U n = get(sp + 4);
    r[0] = allocateBlock(n);
    ip = pop();
  } else if (same(boot.symbol, "strncpy") || same(boot.symbol, "memcpy") ||
             same(boot.symbol, "memmove") || same(boot.symbol, "memset")) {
    U dst = get(sp + 4), src = get(sp + 8), n = get(sp + 12);
    if (n > sizeof image) {
      boot.error = 1;
      return;
    }
    int str = same(boot.symbol, "strncpy"), fill = same(boot.symbol, "memset"),
        end = 0;
    for (U i = 0; i < n && !boot.error; i++) {
      U j = !str && !fill && dst > src ? n - 1 - i : i;
      B c = fill ? (B)src : end ? 0 : *address(src + j);
      *address(dst + j) = c;
      if (str && !c)
        end = 1;
    }
    r[0] = dst;
    ip = pop();
  } else if (same(boot.symbol, "__cxa_atexit")) {
    r[0] = 0;
    ip = pop(); // No teardown in the boot probe.
  } else if (testBoot && (same(boot.symbol,"SEGAAPI_Exit") || (gunGame && same(boot.symbol,"glutLeaveGameMode")))) {
    // The cabinet would reboot. Keep the board available for export.
    testEnded=1;
  } else if (!runtime(boot.symbol))
    boot.error = 4;
}
// Both Jungle binaries repeatedly search lines while building their object
// database. Keep the guest's inclusive final position and newline semantics.
static int jungleLineSearch(void){
  U needle=get(sp+4),line=get(sp+8);
  if(!glSpan(needle,4096) || !glSpan(line,8192))return 0;
  const B *key=address(needle),*text=address(line);
  U len=0,end=0;
  while(len<4096 && key[len] && key[len]!=10)len++;
  while(end<4096 && text[end] && text[end]!=10)end++;
  if(len==4096 || end==4096)return 0;
  r[0]=~0u;
  for(U i=0;i<=end;i++){
    if(text[i]!=key[0])continue;
    U j=0;
    while(j<len && text[i+j]==key[j])j++;
    if(j==len){r[0]=i;break;}
  }
  boot.pc=pop();
  return 1;
}
static void step(void) {
  ip = boot.pc;
  if(((ip==0x82cc52c && shooter==LGJ) || (ip==0x82eeb34 && shooter==LGJSP)) &&
     jungleLineSearch())return;
  if(ip>=PROC_BASE){
    if(shooter && ip==0xffffff44){r[0]=0;boot.pc=pop();return;}
    if(shooter==HOTDEX && ip==0xffffff48){
      sp+=16;psmPending=r[0]!=0;r[0]=0;boot.pc=pop();return;
    }
    if(shooter==HOTDEX && ip>=0xffffff60 && ip<=0xffffff7c){
      if(ip==0xffffff64){gsCallback=get(sp+8);gsContext=get(sp+12);}
      if(ip==0xffffff60 || ip==0xffffff6c)gsCallback=0;
      if(ip==0xffffff70)ip=0xffffff54;
      else{r[0]=0;boot.pc=pop();return;}
    }
    if((ghost||shooter==HOTDEX) && ip>=0xffffff50 && ip<=0xffffff5c){
      if(ip==0xffffff50){
        gsCallback=get(sp+4);gsContext=get(sp+8);
      }else if(ip==0xffffff58){
        gsCallback=gsContext=0;
      }else if(ip==0xffffff5c){
        sp+=16;gsPending=1;
      }else if(ip==0xffffff54 && gsCallback && gsMixFrame!=boot.frames){
        gsMixFrame=boot.frames;
        put(GS_PLANES,GS_LEFT);put(GS_PLANES+4,GS_RIGHT);
        memset(address(GS_LEFT),0,8192);
        push(800);push(GS_PLANES);push(2);push(gsContext);push(0xffffff5c);
        boot.pc=gsCallback;return;
      }
      r[0]=0;boot.pc=pop();return;
    }
    if(ip-PROC_BASE<glCount){imported(ip);boot.pc=ip;return;}
    if(ip==0xffffffa8){if(!vecDepth){boot.error=1;return;}sp+=vecStack[vecDepth-1].source?8:4;nextCtor();boot.pc=ip;return;}
    if (ip == 0xffffffac) {
      sortNext(1);
      boot.pc = ip;
      return;
    }
    if (ip == 0xffffffb0) {
      sp += 4;
      if (reshape) {
        push(boot.height);
        push(boot.width);
        push(0xffffffb8);
        boot.pc = reshape;
        return;
      }
      push(0xffffffc0);
      boot.pc = boot.display;
      return;
    }
    if (ip == 0xffffffb8) {
      sp += 8;
      push(0xffffffc0);
      boot.pc = boot.display;
      return;
    }
    if (ip == 0xffffffc0 && boot.idle) {
      push(0xffffffb4);
      boot.pc = boot.idle;
      return;
    }
    if (ip == 0xffffffb4 || ip == 0xffffffc0) {
      yielded = 1;
      return;
    }
    if (ip == 0xffffffd0 && current) {
      yieldWorker();
      boot.pc = ip;
      return;
    }
  }
  // The standalone JSON unit-test constructor parses hardcoded samples
  // and exercises C++ exceptions. Leave the actual JSON reader in place.
  if(shooter==VF5R && ip==0x8069c82 && get(sp)==0x8067734){boot.pc=pop();return;}
  // SBQU's static weak_ptr test deliberately throws and immediately
  // catches bad_weak_ptr. Resume at its cleanup, retaining the releases.
  if(shooter==VF5R && ip==0x8085c8d){boot.pc=0x8085de9;return;}
  // The compatibility fragment program samples the diffuse map or
  // the compositing base from unit zero. Supply the missing Cg bindings.
  if(shooter==VT3 && !testBoot && (ip==0x81aa0f5 || ip==0x81ac623))r[0]=0;
  // Lightmap-only surfaces have a single UV stream.
  if(shooter==VT3 && !testBoot && ip==0x81aa108)r[0]=1;
  if(shooter==VT3 && !testBoot && ip==0x81a9fd4){
    put(CAB_SYS+0x77a4,0);put(r[5]-0x1c,CAB_SYS+0x77a4);
  }
  if(shooter==VT3 && !testBoot && ip==0x81a9ec0){
    // The matrix binding is a pointer to four byte-sized register indices.
    put(CAB_SYS+0x77a0,0x03020100);put(r[5]-0x1c,CAB_SYS+0x77a0);
  }
  if(shooter==VT3 && !testBoot && ip==0x81a9fb4){
    for(U j=0;j<210;j++)*address(CAB_SYS+0x77b0+j)=4+j;
    put(r[5]-0x1c,CAB_SYS+0x77b0);
  }
  // The .fx renderer has a separate layout from the Cg menu programs.
  // Supply compatibility aliases only for fields present in this stream.
  if(shooter==VT3 && !testBoot && ip==0x81ae8d4){
    U layout=r[3],format=get(r[1]+0x2c);
    if(glSpan(layout,32) && get(layout)==~0u){
      put(layout,0);
      if(format&0x20)put(layout+16,8);
      if(format&0x200)put(layout+24,9);
      if(format&0x400)put(layout+28,10);
    }
  }
  // SBKX tests the Cg, vertex and fragment flags before constructing
  // its default render target. Match the advertised ARB profiles.
  if(shooter==VT3 && !testBoot && (ip==0x8272127 || ip==0x8272b34)){
    *address(0x88d4850)=1;*address(0x88d48f0)=1;*address(0x88d4900)=1;
  }
  // Use the windowed GLX path instead of the embedded XF86 mode switch.
  if(shooter==VT3 && testBoot && ip==0x804d838)put(0x85c0e80,get(0x85c0e80)&~64u);
  if(shooter==VT3 && !testBoot && ip==0x827ae14){
    put(0x88bbe60,get(0x88bbe60)&~64u);
    put(0x88bbe68,VIDEO_W);put(0x88bbe6c,VIDEO_H);
  }
  // Initialize the event pool before a nested input worker can consume it.
  if(shooter==VT3 && !testBoot && (ip==0x826b9e2 || ip==0x826b914 || ip==0x826bc33)){
    U next=get(0x8533240);
    if(next<0x850f240)put(0x8533240,0x850f240);
  }
  // The SBKX effects constructor needs the guest Cg manager even if
  // the renderer did not request it when graphics was initialized.
  if(shooter==VT3 && !testBoot && ip==0x81aeba8 && !get(0x8534054)){
    *address(0x88d4850)=1;
    push(ip);boot.pc=0x8272b34;return;
  }
  if(shooter==VF5FS && ip==FS_OFFLINE){boot.pc=pop();return;}
  if(shooter==VF5){
    for(U j=0;j<sizeof vfOffline/sizeof *vfOffline;j++)if(ip==vfOffline[j]){
      r[0]=0;boot.pc=pop();return;
    }
  }
  // Rev A desktop cabinet, as in LinuxLoader's skipOutrunCabinetCheck.
  // Digital steering has neither motor feedback nor a moving seat.
  if(shooter==OR2 && !testBoot && (ip==0x08103eaa || ip==0x08105d88)){
    r[0]=1;boot.pc=pop();return;
  }
  if (ip >= boot.main && ip < boot.main + 0x14a)
    boot.stage = ip;
  if (ip == 0x815375a || ip == 0x815377e || ip == 0x8153854)
    boot.menu++;
  // Test mode on HOTD4 is a different ELF with its own device calls.
  if(shooter && shooter<=HOTD4SP && (!testBoot || shooter!=HOTD4SP)){
    // These builds statically link the XFree86 video mode client.
    U getModes=shooter==LGJ?0x84f6941:shooter==LGJSP?0x851cca5:0x83c6b19;
    if(shooter<=LGJSP && ip==(shooter==LGJ?0x84f66c8:0x851ca2c)){
      U clock=get(sp+12),mode=get(sp+16);
      cabinetMode(0xacd60b0,0xacd60b4);
      put(clock,get(0xacd6000));memcpy(address(mode),address(0xacd6004),36);
      r[0]=1;boot.pc=pop();return;
    }
    if(ip==getModes){
      cabinetMode(get(sp+12),get(sp+16));r[0]=1;boot.pc=pop();return;
    }
    if((shooter==LGJ && (ip==0x84f7865||ip==0x84f811b)) ||
       (shooter==LGJSP && (ip==0x851dbc9||ip==0x851e47f))){
      r[0]=1;boot.pc=pop();return;
    }
  }
  if(rambo){
    if(ip==RAMBO_amDongleUserInfoEx){
      put(get(sp+12),0x4c514253);
      r[0]=0;boot.pc=pop();return;
    }
    if(ip==RAMBO_amDongleIsDevelop || ip==RAMBO_RELOAD){
      r[0]=ip==RAMBO_RELOAD && !(get(sp+4)&255) && (keys&32);
      boot.pc=pop();return;
    }
  }
  U init=ghost?GSEVO_amDongleInit:rambo?RAMBO_amDongleInit:gunGame?HOTD4_amDongleInit:ABC_amDongleInit;
  U update=ghost?GSEVO_amDongleUpdate:rambo?RAMBO_amDongleUpdate:gunGame?HOTD4_amDongleUpdate:ABC_amDongleUpdate;
  U available=ghost?GSEVO_amDongleIsAvailable:rambo?RAMBO_amDongleIsAvailable:gunGame?HOTD4_amDongleIsAvailable:ABC_amDongleIsAvailable;
  if(shooter){
    static const U cabinet[][3]={
#define CABINET(x) {x##_amDongleInit,x##_amDongleUpdate,x##_amDongleIsAvailable}
      CABINET(LGJ),CABINET(LGJSP),CABINET(HOTD4SP),CABINET(HOTDEX),CABINET(EXTEST),
      CABINET(OR2),CABINET(VF5),CABINET(VF5FS),CABINET(VF5R),CABINET(VT3),CABINET(ORTEST),CABINET(VTTEST)
#undef CABINET
    };
    U idx=shooter==HOTDEX && testBoot?4:shooter-1;
    if(PAD_GAME)idx=testBoot && shooter==OR2?10:testBoot && shooter==VT3?11:shooter;
    const U *api=cabinet[idx];init=api[0];update=api[1];available=api[2];
  }
  if(!(gunGame && !rambo && !ghost && (!shooter || shooter==HOTD4SP) && testBoot) && (ip==init || ip==update || ip==available)){
    r[0]=ip==available;
    boot.pc = pop();
    return;
  }
  U op = byte();
  if (op == 0xf0 || op == 0x2e || op == 0x3e)
    op = byte(); // branch prediction hint
  boot.steps++;
  U size = 32;
  if (op == 0x66 && *address(ip) != 15) {
    size = 16;
    op = byte();
  }
  if ((op==0x89 || op==0x8b) && size==32){
    U m=byte(), k=m>>3&7;
    if(m>=192){
      if(op==0x89)r[m&7]=r[k];else r[k]=r[m&7];
    }else{
      U addr=ea(m);
      if(op==0x89)writeop(m,addr,32,r[k]);else r[k]=get(addr);
    }
  } else if ((op < 64 && (op & 7) < 6) ||
      (op >= 128 && op <= 139 && op != 130 && op != 134 && op != 135) ||
      op == 0x8d || op == 0xc6 || op == 0xc7)
    integer(op, size);
  else if (op >= 0x70 && op <= 0x7f) {
    U d = disp();
    if (branch(op))
      ip += d;
  } else if (op >= 0x40 && op <= 0x4f) {
    U c = cf;
    r[op & 7] = alu(op < 72 ? 0 : 5, r[op & 7], 1, 32);
    cf = c;
  } else if (op >= 0x50 && op < 0x58)
    push(r[op & 7]);
  else if (op >= 0x58 && op < 0x60)
    r[op & 7] = pop();
  else if (op >= 0xb8 && op <= 0xbf)
    writeop(192 + (op & 7), 0, size, literal(size));
  else
    switch (op) {
    case 0xcd:
      // i386 gettid, scoped to the emulated scheduler.
      if((rambo||ghost||shooter) && byte()==0x80 && r[0]==224)r[0]=current+1;
      else boot.error=2;
      break;
    case 0x68:
      push(imm());
      break;
    case 0xe8: {
      U offset = imm();
      push(ip);
      ip += offset;
      break;
    }
    case 0xc9:
      sp = bp;
      bp = pop();
      break;
    case 0xc3:
      ip = pop();
      if (ip == 0xfffffff0) {
        U argv = get(sp + 12), argc = get(sp + 8);
        push(argv + 4 * (argc + 1));
        push(argv);
        push(argc);
        push(0xfffffff4);
        ip = boot.main;
        boot.stage = ip;
      }
      break;
    case 0xeb: {
      U d = disp();
      ip += d;
      break;
    }
    case 0x9c:push(0x202|cf|(pf<<2)|(zf<<6)|(sf<<7)|(of<<11)|idFlag);break;
    case 0x9d:{
      U v=pop();
      cf=v&1;pf=v>>2&1;zf=v>>6&1;sf=v>>7&1;of=v>>11&1;idFlag=v&0x200000;
      break;
    }
    case 0x9b:break; // WAIT, no asynchronous x87 exceptions
    case 0x9e:cf=r[0]>>8&1;pf=r[0]>>10&1;zf=r[0]>>14&1;sf=r[0]>>15&1;break;
    case 0x90:
      break;
    case 0xed:
    case 0xef: {
      U port = r[2] & 65535;
      if (port >= 0x600)
        boot.error = 2;
      else if (op == 0xed)
        r[0] = ports[port];
      else
        ports[port] = r[0];
      break;
    }
    case 0xe6:
      if (byte() != 128)
        boot.error = 2;
      break;
    case 0x6a:
      push(disp());
      break;
    case 0x69:
    case 0x6b: {
      U m = byte(), x = readop(m, m < 192 ? ea(m) : 0, size);
      if(size==16){
        int factor;
        if(op==0x69){
          U lo=byte();factor=(int16_t)(lo|(byte()<<8));
        }else factor=(int8_t)byte();
        int product=(int16_t)x*factor;
        writeop(192+((m>>3)&7),0,16,(U)product);
        cf=of=product!=(int16_t)product;
      }else r[(m >> 3) & 7] = x * (op == 0x69 ? imm() : disp());
      break;
    }
    case 0xdd: {
      U m = byte(), k = m >> 3 & 7;
      if (m >= 192) {
        if(k==4||k==5){
          double a=fp[top],b=fp[(top+m)&7];
          sw=(a!=a||b!=b)?0x4500:a<b?0x100:a==b?0x4000:0;
          if(k==5)top=(top+1)&7;
          break;
        }
        if (k != 3) {
          boot.error = 2;
          break;
        }
        fp[(top + m) & 7] = fp[top];
        top = (top + 1) & 7;
        break;
      }
      U a = ea(m);
      if (k == 0) {
        top = (top - 1) & 7;
        fp[top] = read64(a);
      } else if(k==1){
        // FISTTP m64int truncates independently of the x87 rounding mode.
        double x=fp[top];
        uint64_t v=x>=-0x1p63 && x<0x1p63?(uint64_t)(int64_t)x:1ull<<63;
        put(a,v);put(a+4,v>>32);top=(top+1)&7;
      } else if (k == 2 || k == 3) {
        write64(a, fp[top]);
        if (k == 3)
          top = (top + 1) & 7;
      } else
        boot.error = 2;
      break;
    }
    case 0xd9: {
      U m = byte(), k = (m >> 3) & 7;
      if (m >= 192) {
        U j = (top + m) & 7;
        double v = fp[j];
        if(m==0xf8 || m==0xf5){
          double y=fp[(top+1)&7],x=fp[top];
          double q=roundX87(x/y,m==0xf8?0xc00:0);
          fp[top]=x-q*y;
          U low=__builtin_fabs(q)<0x1p52?((U)(int64_t)q&7):0;
          sw=(sw&~0x4700)|((low&1)<<9)|((low&2)<<13)|((low&4)<<6);
        }else if(m==0xf2){
          double x=fp[top];
          if(__builtin_isfinite(x) && __builtin_fabs(x)>=0x1p63)sw|=0x400;
          else{
            if(__builtin_isfinite(x)){
              while(__builtin_fabs(x)>1e9)
                x-=__builtin_copysign(6.283185307179586*0x1p26,x)*(int64_t)(__builtin_fabs(x)/(6.283185307179586*0x1p26));
              fp[top]=sine(x)/sine(x+1.5707963267948966);
            }else fp[top]=__builtin_nan("");
            top=(top-1)&7;fp[top]=1.0;sw&=~0x400;
          }
        }else if(m==0xfb){
          double x=fp[top];
          fp[top]=sine(x);top=(top-1)&7;
          fp[top]=sine(x+1.5707963267948966);
          sw&=~0x400;
        }else if(m==0xfe || m==0xff){
          fp[top]=sine(fp[top]+(m==0xff?1.5707963267948966:0));
          sw&=~0x400;
        }else if (m == 0xf3) {
          U n = (top + 1) & 7;
          fp[n] = angle(fp[n], fp[top]);
          top = n;
        } else if (m == 0xe1)
          fp[top] = __builtin_fabs(fp[top]);
        else if (m == 0xe0)
          fp[top] = -fp[top];
        else if (m == 0xfd) {
          // FSCALE truncates ST(1) regardless of the guest rounding mode.
          double e=fp[(top+1)&7];
          if(e!=e)fp[top]=e;
          else{
            int scale=e>2100?2100:e< -2100?-2100:(int)e;
            while(scale>1023){fp[top]*=0x1p1023;scale-=1023;}
            while(scale< -1022){fp[top]*=0x1p-1022;scale+=1022;}
            Real factor={.u={0,(U)(scale+1023)<<20}};
            fp[top]*=factor.d;
          }
        }else if(m==0xf0){
          fp[top]=exponential(fp[top]*0.6931471805599453)-1;
        }else if(m==0xf1 || m==0xf9){
          U next=(top+1)&7;
          fp[next]*=logarithm(fp[top]+(m==0xf9))/0.6931471805599453;
          top=next;
        }else if(m>=0xe9 && m<=0xed){
          static const double constants[]={3.321928094887362,1.4426950408889634,
            3.141592653589793,0.3010299956639812,0.6931471805599453};
          top=(top-1)&7;fp[top]=constants[m-0xe9];
        }else if (m == 0xfc) {
          fp[top]=roundX87(fp[top],cw);
          boot.rounds++;
        } else if (m == 0xfa)
          fp[top] = __builtin_sqrt(fp[top]);
        else if (m == 0xe8 || m == 0xee) {
          top = (top - 1) & 7;
          fp[top] = m == 0xe8 ? 1.0 : 0;
        } else if (k == 1) {
          fp[j] = fp[top];
          fp[top] = v;
        } else if (!k) {
          top = (top - 1) & 7;
          fp[top] = v;
        } else
          boot.error = 2;
      } else {
        U a = ea(m);
        if (k == 7)
          writeop(m, a, 16, cw);
        else if (k == 5)
          cw = get(a) & 65535;
        else if (!k) {
          top = (top - 1) & 7;
          fp[top] = fl(get(a));
        } else if (k == 2 || k == 3) {
          put(a, bits(fp[top]));
          if (k == 3)
            top = (top + 1) & 7;
        } else
          boot.error = 2;
      }
      break;
    }
    case 0xfc:
      break;
    case 0x66: {
    vectorMove:
      if (byte() != 15) {
        boot.error = 2;
        break;
      }
      U op2 = byte(), m = byte(), k = m >> 3 & 7, j = m & 7,
        a = m < 192 ? ea(m) : 0;
      if(op2>=0x40 && op2<=0x4f){
        U word=readop(m,a,16);
        if(branch(op2))writeop(192+k,0,16,word);
        break;
      }
      if (op2 == 0xaf) {
        int product = (int16_t)r[k] * (int16_t)readop(m, a, 16);
        cf = of = product != (int16_t)product;
        writeop(192 + k, 0, 16, product);
        break;
      }
      if (op2 == 0x2e || op2 == 0x2f) {
        Real x = {.u = {scalar[k], lanes[k][0]}},
             y = {.u = {scalar[j], lanes[j][0]}};
        if (m < 192)
          y.d = read64(a);
        pf = x.d != x.d || y.d != y.d;
        zf = pf || x.d == y.d;
        cf = pf || x.d < y.d;
        sf = of = 0;
        break;
      }
      if (op2 == 0xb6 || op2 == 0xbe) {
        U v = readop(m, a, 8);
        writeop(192 + k, 0, 16, op2 == 0xb6 ? v : (U)(int8_t)v);
        break;
      }
      if(sse2Op(op2,m,a))break;
      if (op2 == 0x6e) {
        scalar[k] = readop(m, a, 32);
        for (int i = 0; i < 3; i++)
          lanes[k][i] = 0;
        break;
      }
      if (op2 == 0x7e) {
        writeop(m, a, 32, scalar[k]);
        break;
      }
      for (int i = 0; i < 4; i++) {
        U *x = i ? &lanes[k][i - 1] : &scalar[k],
          *yp = i ? &lanes[j][i - 1] : &scalar[j],
          y = m < 192 ? get(a + 4 * i) : *yp;
        if (op2 == 0x55)
          *x = ~*x & y;
        else if (op2 == 0x54)
          *x &= y;
        else if (op2 == 0x56)
          *x |= y;
        else if (op2 == 0x57 || op2 == 0xef)
          *x ^= y;
        else if (op2 == 0x28 || op2 == 0x6f || op2 == 0x10)
          *x = y;
        else if (op2 == 0x29 || op2 == 0x7f || op2 == 0x11) {
          if (m < 192)
            put(a + 4 * i, *x);
          else
            *yp = *x;
        } else
          boot.error = 2;
      }
      break;
    }
    case 0xf2:
    case 0xf3: {
      U rep = *address(ip);
      if(op==0xf3 && rep==15 && (*address(ip+1)==0x6f || *address(ip+1)==0x7f))
        goto vectorMove;
      if (rep == 0xa6 || rep == 0xae || rep == 0xa4 || rep == 0xaa) {
        ip++;
        while (r[1] && !boot.error) {
          U x = (rep & 8) ? r[0] : *address(r[6]++);
          if (rep & 2)
            alu(7, x, *address(r[7]++), 8);
          else
            *address(r[7]++) = x;
          r[1]--;
          if ((rep & 2) && zf != (op == 0xf3))
            break;
        }
        break;
      }
      if (*address(ip) == 0xab || *address(ip) == 0xa5) {
        U copy = byte() == 0xa5;
        if (r[1] > sizeof image / 4) {
          boot.error = 1;
          break;
        }
        while (r[1]) {
          put(r[7], copy ? get(r[6]) : r[0]);
          if (copy)
            r[6] += 4;
          r[7] += 4;
          r[1]--;
        }
        break;
      }
      if (byte() != 0x0f) {
        boot.error = 2;
        break;
      }
      U code = byte(), m = byte(), k = (m >> 3) & 7;
      U a = m < 192 ? ea(m) : 0, j = m & 7, v = m < 192 ? get(a) : scalar[j];
      if(op==0xf2 && code==0xd0){
        Vec x=xmm(k),y=xmm(j);
        if(m<192)for(U i=0;i<4;i++)y.u[i]=get(a+4*i);
        for(U i=0;i<4;i++)x.f[i]=(i&1)?x.f[i]+y.f[i]:x.f[i]-y.f[i];
        setXmm(k,x);break;
      }
      if(op==0xf2 && (code==0x7c||code==0x7d)){
        Vec x=xmm(k),y=xmm(j),dst;
        if(m<192)for(U i=0;i<4;i++)y.u[i]=get(a+4*i);
        for(U i=0;i<4;i++){
          float *src=i<2?x.f:y.f;
          U l=2*(i&1);
          dst.f[i]=code==0x7c?src[l]+src[l+1]:src[l]-src[l+1];
        }
        setXmm(k,dst);break;
      }
      if(code==0x70){
        Vec src=xmm(j);
        if(m<192)for(U i=0;i<4;i++)src.u[i]=get(a+i*4);
        U mask=byte(),base=op==0xf3?4:0;
        Vec dst=src;
        for(U i=0;i<4;i++)dst.w[base+i]=src.w[base+((mask>>(i*2))&3)];
        setXmm(k,dst);
        break;
      }
      if(op==0xf3 && code==0x7e){
        scalar[k]=v;lanes[k][0]=m<192?get(a+4):lanes[j][0];
        lanes[k][1]=lanes[k][2]=0;
        break;
      }
      if(op==0xf2 && code==0xf0 && m<192){
        scalar[k]=v;
        for(U l=0;l<3;l++)lanes[k][l]=get(a+4+4*l);
        break;
      }
      if (op == 0xf2 || code == 0x5a) {
        union D {
          double d;
          U u[2];
        } dx = {.u = {scalar[k], lanes[k][0]}},
          dy = {.u = {v, m < 192 ? get(a + 4) : lanes[j][0]}};
        if(code==0xc2){
          double x=dx.d,y=dy.d;
          U un=x!=x||y!=y;
          U tests[]={x==y,x<y,x<=y,un,x!=y,!(x<y),!(x<=y),!un};
          scalar[k]=lanes[k][0]=0u-tests[byte()&7];
          break;
        }
        if (code == 0x5a && op == 0xf2) {
          scalar[k] = bits((float)dy.d);
          break;
        }
        if (code == 0x5a)
          dx.d = fl(v);
        else if (code == 0x10){
          dx = dy;
          if((shooter==VF5FS || shooter==VF5R) && m<192)lanes[k][1]=lanes[k][2]=0;
        }
        else if (code == 0x11) {
          if (m < 192) {
            put(a, dx.u[0]);
            put(a + 4, dx.u[1]);
          } else {
            scalar[j] = dx.u[0];
            lanes[j][0] = dx.u[1];
          }
          break;
        } else if(code==0x51)dx.d=__builtin_sqrt(dy.d);
        else if (code == 0x59)
          dx.d *= dy.d;
        else if (code == 0x58)
          dx.d += dy.d;
        else if(code==0x5d)dx.d=dx.d<dy.d?dx.d:dy.d;
        else if(code==0x5f)dx.d=dx.d>dy.d?dx.d:dy.d;
        else if (code == 0x5c)
          dx.d -= dy.d;
        else if (code == 0x5e)
          dx.d /= dy.d;
        else if (code == 0x2a)
          dx.d = (int32_t)readop(m, a, 32);
        else if(code==0x2d){
          r[k]=(int32_t)roundX87(dy.d,mxcsr>>3);break;
        }else if (code == 0x2c) {
          r[k] = (int32_t)dy.d;
          break;
        } else
          boot.error = 2;
        scalar[k] = dx.u[0];
        lanes[k][0] = dx.u[1];
        break;
      }
      float x = fl(scalar[k]), y = fl(v);
      switch (code) {
      case 0x10:
        // A memory MOVSS clears the upper 96 bits, a register MOVSS preserves them.
        if((shooter==VF5FS || shooter==VF5R) && m<192)lanes[k][0]=lanes[k][1]=lanes[k][2]=0;
        scalar[k] = v;
        break;
      case 0x11:
        if (m < 192)
          put(a, scalar[k]);
        else
          scalar[j] = scalar[k];
        break;
      case 0x2a:
        scalar[k] = bits((float)(int32_t)readop(m, a, 32));
        break;
      case 0x2d:
        r[k]=(int32_t)roundX87(y,mxcsr>>3);
        break;
      case 0x2c:
        r[k] = (int32_t)y;
        break;
      case 0xc2: {
        U pred = byte() & 7;
        int test[] = {x == y, x < y,    x <= y,    x != x || y != y,
                      x != y, !(x < y), !(x <= y), x == x && y == y};
        scalar[k] = 0u - test[pred];
        break;
      }
      case 0x52:scalar[k]=bits(1.0f/__builtin_sqrtf(y));break;
      case 0x53:scalar[k]=bits(1.0f/y);break;
      case 0x51:
        scalar[k] = bits(__builtin_sqrtf(y));
        break;
      case 0x58:
        scalar[k] = bits(x + y);
        break;
      case 0x59:
        scalar[k] = bits(x * y);
        break;
      case 0x5c:
        scalar[k] = bits(x - y);
        break;
      case 0x5e:
        scalar[k] = bits(x / y);
        break;
      case 0x5d:
        scalar[k] = bits(x < y ? x : y);
        break;
      case 0x5f:
        scalar[k] = bits(x > y ? x : y);
        break;
      default:
        boot.error = 2;
      }
      break;
    }
    case 0x0f:
      if(*address(ip)==0xa2){
        ip++;
        U leaf=r[0];
        r[0]=r[1]=r[2]=r[3]=0;
        if(!leaf){r[0]=1;r[3]=0x756e6547;r[2]=0x49656e69;r[1]=0x6c65746e;}
        if(leaf==1){r[0]=0xf43;r[1]=1;r[2]=0xbfebfbff;}
      }else extended();
      break;
    case 0xe9: {
      U offset = imm();
      ip += offset;
      break;
    }
    case 0x8d: {
      U m = byte();
      r[(m >> 3) & 7] = ea(m);
      break;
    }
    case 0xa3:
      put(imm(), r[0]);
      break;
    case 0xa1:
      r[0] = get(imm());
      break;
    case 0xc1:
    case 0xd1:
    case 0xd3: {
      U m = byte(), k = m >> 3 & 7, a = m < 192 ? ea(m) : 0,
        x = readop(m, a, size),
        n = (op == 0xd1   ? 1
             : op == 0xc1 ? byte()
                          : r[1]) &
            31;
      if (n) {
        if (k == 0) {
          // ROL AX,8 swaps the two bytes in ADX header fields. The carry
          // comes from the wrapped bit even for a full 16-bit turn.
          U shift=n%size;
          if(shift)x=(x<<shift)|(x>>(size-shift));
          cf=x&1;
          if(n==1)of=((x>>(size-1))&1)^cf;
          writeop(m,a,size,x);
          break;
        }
        if(k==1){writeop(m,a,size,rotateRight(x,size,n));break;}
        cf = k == 4 ? (x >> (32 - n)) & 1 : (x >> (n - 1)) & 1;
        if (k == 4)
          x <<= n;
        else if (k == 5)
          x >>= n;
        else if (k == 7)
          x = (int32_t)x >> n;
        else
          boot.error = 2;
        writeop(m, a, size, flags(x, size));
      }
      break;
    }
    case 0xff: {
      U m = byte(), k = m >> 3 & 7, a = m < 192 ? ea(m) : 0,
        x = readop(m, a, 32);
      if (m == 0x25 && a>=get(dynamic[23]) && (a-get(dynamic[23]))/4<boot.imports)
        imported(a);
      else if(shooter==VF5 && k==2 && m<192 && a==0x85f7928+0x38){
        // Inline GLIBCPP stringbuf setup dispatches through its shared vtable.
        U buf=get(sp);
        if(get(buf)!=0x85f7928 || !vfStringBuffer(buf,get(buf+44)))boot.error=1;
        else r[0]=buf;
      }
      else if (k == 2 || k == 4) {
        if (k == 2)
          push(ip);
        ip = x;
      } else if (k == 6)
        push(x);
      else if (k < 2) {
        U c = cf;
        writeop(m, a, 32, alu(k ? 5 : 0, x, 1, 32));
        cf = c;
      } else
        boot.error = 2;
      break;
    }
    case 0x98:
      r[0] = size==16 ? (r[0]&0xffff0000u) | (uint16_t)(int8_t)r[0]
                      : (U)(int16_t)r[0];
      break;
    case 0x99:
      r[2] = (int32_t)r[0] >> 31;
      break;
    case 0xa8:
    case 0xa9: {
      U w = op == 0xa8 ? 8 : size;
      alu(4, r[0], literal(w), w);
      break;
    }
    case 0xf6:
    case 0xf7: {
      U w = op == 0xf6 ? 8 : size, m = byte(), k = m >> 3 & 7,
        a = m < 192 ? ea(m) : 0, x = readop(m, a, w);
      if (!k)
        alu(4, x, literal(w), w);
      else if (k == 2 || k == 3)
        writeop(m, a, w, k == 2 ? ~x : alu(5, 0, x, w));
      else if (w == 8 && k == 4) {
        U v = (r[0] & 255) * x;
        writeop(192, 0, 16, v);
        cf = of = v > 255;
      } else if (w == 32 && (k == 4 || k == 5)) {
        uint64_t v = k == 4 ? (uint64_t)r[0] * x
                            : (uint64_t)((int64_t)(int32_t)r[0] * (int32_t)x);
        r[0] = v;
        r[2] = v >> 32;
        cf = of = !!r[2];
      } else if (w == 32 && x && (k == 6 || k == 7)) {
        uint64_t v = ((uint64_t)r[2] << 32) | r[0];
        if (k == 6) {
          r[0] = v / x;
          r[2] = v % x;
        } else if (v == 1ull << 63 && x == ~0u)
          boot.error = 2;
        else {
          r[0] = (int64_t)v / (int32_t)x;
          r[2] = (int64_t)v % (int32_t)x;
        }
      } else
        boot.error = 2;
      break;
    }
    case 0xc2: {
      U n = literal(16);
      ip = pop();
      sp += n;
      break;
    }
    case 0x86:
    case 0x87: {
      U m = byte(), k = 192 + (m >> 3 & 7), a = m < 192 ? ea(m) : 0,
        w = op == 0x86 ? 8 : size, v = readop(m, a, w);
      writeop(m, a, w, readop(k, 0, w));
      writeop(k, 0, w, v);
      break;
    }
    case 0xdf:
    case 0xdb: {
      U m = byte(), k = m >> 3 & 7;
      if(op==0xdb&&m>=192&&m<224){
        U cond[]={cf,zf,cf|zf,pf};
        if(!cond[k])fp[top]=fp[(top+m)&7];
        break;
      }
      if(m>=0xe8&&m<0xf8){
        double a=fp[top],b=fp[(top+m)&7];pf=a!=a||b!=b;zf=pf||a==b;cf=pf||a<b;sf=of=0;
        if(op==0xdf)top=(top+1)&7;break;
      }
      if(op==0xdf&&m==0xe0){writeop(192,0,16,sw|(top<<11));break;}
      if (m >= 192) {
        boot.error = 2;
        break;
      }
      U a = ea(m);
      if ((op == 0xdf && k == 7) || k == 1 || k == 2 || k == 3) {
        int64_t v = (int64_t)fp[top];
        if (k == 7) {
          put(a, v);
          put(a + 4, (uint64_t)v >> 32);
        } else
          writeop(m, a, op == 0xdf ? 16 : 32, v);
        if(k!=2)top = (top + 1) & 7;
      } else if (op == 0xdf && k == 5) {
        top = (top - 1) & 7;
        fp[top] = (int64_t)(((uint64_t)get(a + 4) << 32) | get(a));
      } else if (!k) {
        top = (top - 1) & 7;
        fp[top] = op == 0xdb ? (int32_t)get(a) : (int16_t)get(a);
      } else
        boot.error = 2;
      break;
    }
    case 0xda:
    case 0xd8:
    case 0xdc:
    case 0xde: {
      U m = byte(), k = m >> 3 & 7, j = (top + m) & 7,
        reverse = op != 0xd8 && m >= 192;
      if(op==0xda&&m>=192&&m<224){
        U cond[]={cf,zf,cf|zf,pf};if(cond[k])fp[top]=fp[j];break;
      }
      if((op==0xda&&m==0xe9)||(op==0xde&&m==0xd9)){
       double a=fp[top],b=fp[(top+1)&7];
       sw=(a!=a||b!=b)?0x4500:a<b?0x100:a==b?0x4000:0;
       top=(top+2)&7;break;
      }
      double *x = &fp[reverse ? j : top], y = m >= 192 ? fp[reverse ? top : j]
                                              : op==0xda ? (double)(int32_t)get(ea(m)) : op==0xde ? (double)(int16_t)get(ea(m)) : op == 0xdc ? read64(ea(m))
                                                           : fl(get(ea(m)));
      if (reverse && k >= 4)
        k ^= 1;
      if (k == 0)
        *x += y;
      else if (k == 1)
        *x *= y;
      else if (k == 4)
        *x -= y;
      else if (k == 5)
        *x = y - *x;
      else if (k == 6)
        *x /= y;
      else if (k == 7)
        *x = y / *x;
      else
        boot.error = 2;
      if (op == 0xde && m>=192)
        top = (top + 1) & 7;
      break;
    }
    case 0xa2:
      *address(imm()) = r[0];
      break;
    case 0xa0:
      writeop(192, 0, 8, *address(imm()));
      break;
    case 0xb0:
    case 0xb1:
    case 0xb2:
    case 0xb3:
    case 0xb4:
    case 0xb5:
    case 0xb6:
    case 0xb7:
      writeop(192 + (op & 7), 0, 8, byte());
      break;
    case 0xfe: {
      U m = byte(), a = m < 192 ? ea(m) : 0, c = cf;
      writeop(m, a, 8, alu(m & 8 ? 5 : 0, readop(m, a, 8), 1, 8));
      cf = c;
      break;
    }
    case 0xc0:
    case 0xd0:
    case 0xd2: {
      U m = byte(), k = m >> 3 & 7, a = m < 192 ? ea(m) : 0,
        x = readop(m, a, 8),
        n = (op == 0xd0   ? 1
             : op == 0xc0 ? byte()
                          : r[1]) &
            31;
      if (n) {
        if(k==1){writeop(m,a,8,rotateRight(x,8,n));break;}
        cf = k == 4 ? (n > 8 ? 0 : (x >> (8 - n)) & 1) : (x >> (n - 1)) & 1;
        if (k == 4)
          x <<= n;
        else if (k == 5)
          x >>= n;
        else if (k == 7)
          x = (int8_t)x >> n;
        else
          boot.error = 2;
        writeop(m, a, 8, flags(x, 8));
      }
      break;
    }
    case 0xab:
    case 0xaa:
    case 0xa5:
    case 0xa4: {
      U w = op & 1 ? size : 8, v = r[0];
      if (op < 0xaa) {
        v = get(r[6]);
        r[6] += w / 8;
      }
      writeop(0, r[7], w, v);
      r[7] += w / 8;
      break;
    }
    default:
      boot.error = 2;
    }
  if(!ip && !boot.error){boot.error=1;boot.fault=get(sp);}
  if (!boot.error)
    boot.pc = ip;
}
