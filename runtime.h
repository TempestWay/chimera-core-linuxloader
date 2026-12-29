#include "sound.h"
#include "tree.h"
#include "sort.h"
// Only guest tokens cross the emulated glX function-pointer boundary.
#define PROC_BASE 0xfff00000u
static char glNames[2048][80];
static U glCount;
static U glProc(U a){
  char name[80]={0};
  for(U i=0;i<79;i++)if(!(name[i]=*address(a+i)))break;
  if(name[0]!='g'||name[1]!='l')return 0;
  for(U i=0;i<glCount;i++)if(same(glNames[i],name))return PROC_BASE+i;
  if(glCount==2048)return 0;
  memcpy(glNames[glCount],name,80);
  return PROC_BASE+glCount++;
}
static U visibility, reshape;
#include "format.h"
#include "strings.h"
#include "workers.h"
static int prefix(const char *a, const char *b) {
  while (*b && *a == *b) {
    a++;
    b++;
  }
  return !*b;
}
#include "streams.h"
#include "ghost.h"
#include "ride.h"
static void cabinetMode(U count,U list){
  U mode=(CAB_SYS+0x6000),w=shooter==LGJSP?2048:shooter==HOTD4SP?2560:VIDEO_W;
  U total=w>1360?w+320:1792;
  put(count,1);put(list,mode+64);put(mode+64,mode);
  put(mode,shooter?(total*795*60+999)/1000:85500);put(mode+4,w|((w+64)<<16));put(mode+8,(w+176)|(total<<16));
  put(mode+12,VIDEO_H<<16);put(mode+16,(VIDEO_H+3)|((VIDEO_H+10)<<16));put(mode+20,VIDEO_H+27);
}
// VF5 parses timestamps and cabinet identifiers with simple ERE captures.
static U cabinetMatch(U pat,U input,U count,U out){
  if(count>64 || (count && !glSpan(out,count*8)))return 1;
  U pos=0,depth=0,caps=0,groups[8];
  for(U i=0;i<count;i++){put(out+i*8,~0u);put(out+i*8+4,~0u);}
  B *p=address(pat);
  if(*p=='^')p++;
  while(*p){
    if(*p=='('){
      if(depth>=8)return 1;
      groups[depth++]=++caps;
      if(p[1]=='-' && p[2]==')' && p[3]=='?' && *address(input+pos)!='-'){p+=4;depth--;continue;}
      if(p[1]==92 && p[2]=='.' && !*address(input+pos)){depth--;break;}
      if(caps<count)put(out+caps*8,pos);
      p++;continue;
    }
    if(*p==')'){
      if(!depth)return 1;
      U i=groups[--depth];
      if(i<count)put(out+i*8+4,pos);
      p++;if(*p=='?')p++;
      continue;
    }
    U lo=*p++,hi=lo,min=1,max=1;
    if(lo=='[' && p[0] && p[1]=='-' && p[2] && p[3]==']'){lo=p[0];hi=p[2];p+=4;}
    else if(lo==92 && *p)lo=hi=*p++;
    else if(lo=='.'){lo=1;hi=255;}
    if(*p=='{'){
      p++;min=max=*p++-'0';
      if(*p==','){p++;max=*p++-'0';}
      if(*p++!='}')return 1;
    }else if(*p=='+' || *p=='*'){min=*p++=='+';max=~0u;}
    U j=0;
    while(j<max){
      U c=*address(input+pos);
      if(!c || c<lo || c>hi)break;
      pos++;j++;
    }
    if(j<min)return 1;
  }
  if(count){put(out,0);put(out+4,pos);}
  return 0;
}
// VF5 uses i386 Itanium ABI RTTI for its Widget hierarchy. Walk public
// subobjects and reject ambiguous targets. All offsets are guest offsets.
typedef struct {U src,srcType,dstType,seen,found,budget;} VfCast;
static int vfVisit(VfCast *c,U obj,U type,U depth){
  if(!c->budget || depth>32 || !glSpan(type,8) || !glSpan(obj,4))return 0;
  c->budget--;
  if(type==c->srcType && obj==c->src)c->seen=1;
  if(type==c->dstType){
    if(c->found && obj!=c->found)return 0;
    c->found=obj;
  }
  U kind=get(type);
  if(kind==(shooter==VF5FS?0x8bb27a0:shooter==VF5R?0x89a7070:0x85f7998))return glSpan(type,12) && vfVisit(c,obj,get(type+8),depth+1);
  if(kind!=(shooter==VF5FS?0x8bb2540:shooter==VF5R?0x89a6dc0:0x85f79c8))return kind==(shooter==VF5FS?0x8bb26b0:shooter==VF5R?0x89a6f40:0x85f7b78);
  if(!glSpan(type,16))return 0;
  U count=get(type+12);
  if(count>64 || !glSpan(type,16+count*8))return 0;
  for(U i=0;i<count;i++){
    U base=type+16+8*i,flags=get(base+4);
    if(!(flags&2))continue;
    U off=(int)flags>>8;
    if(flags&1){
      U slot=get(obj)+off;
      if(!glSpan(slot,4))return 0;
      off=get(slot);
    }
    if(!vfVisit(c,obj+off,get(base),depth+1))return 0;
  }
  return 1;
}
static int runtime(const char *name) {
  static U completed[12],mainWait;
  U a = boot.args[0], b = boot.args[1], n = boot.args[2], result = 0;
#define IS(x) same(name, x)
  if(shooter && IS("glXChooseFBConfigSGIX"))name="glXChooseFBConfig";
  if(shooter && IS("glXCreateContextWithConfigSGIX"))name="glXCreateNewContext";
  if(shooter && IS("glXDestroyGLXPbufferSGIX"))name="glXDestroyPbuffer";
  if(shooter && IS("open64"))name="open";
  if((shooter==VF5 || shooter==VF5R) && IS("mallinfo")){
    // The i386 caller supplies storage for ten 32-bit counters.
    if(!glSpan(a,40))return 0;
    U arena=heap-(shooter==VF5?0xb500000:0xad00000),freeBytes=0,freeCount=0;
    for(U i=0;i<blockCount;i++)if(!blocks[i].used){
      freeBytes+=blocks[i].capacity;freeCount++;
    }
    memset(address(a),0,40);put(a,arena);put(a+4,freeCount);
    put(a+28,arena-freeBytes);put(a+32,freeBytes);result=a;
  }else if(shooter==VF5 && IS("__fxstat")){
    if(b<100 || b>=100+FILE_COUNT || !handles[b-100].id)result=~0u;
    else{
      if(!glSpan(n,88))return 0;
      memset(address(n),0,88);put(n+16,0100444);put(n+20,1);
      put(n+44,handles[b-100].size);put(n+48,4096);
    }
  }else if((shooter==VF5 && (IS("mmap") || IS("munmap"))) || (shooter==VF5FS && (IS("mmap64") || IS("munmap")))){
    // Guest MAP_PRIVATE mappings are independent of fd lifetime and of
    // the transient ZIP inflate buffer. Retain allocation bases for unmap.
    static struct {U base,ptr,len;} maps[256];
    result=~0u;
    if(IS("munmap")){
      for(U i=0;i<256;i++)if(maps[i].ptr==a && a && b && b<=maps[i].len){
        releaseBlock(maps[i].base);maps[i].ptr=0;result=0;break;
      }
    }else{
      U fd=boot.args[4],off=get(sp+24);
      if((IS("mmap64") && get(sp+28)) || a || !b || b>MAX_ENTRY || boot.args[3]!=2 || fd<100 || fd>=100+FILE_COUNT)return 0;
      File *f=handles+fd-100;
      if(!f->id || f->id>entryCount || off>=f->size)return 0;
      U take=f->size-off;if(take>b)take=b;
      for(U i=0;i<256;i++)if(!maps[i].ptr){
        U base=allocateBlock(b+4095),ptr=(base+4095)&~4095u;
        if(!base)return 0;
        if(!readEntry(f->id,off,address(ptr),take)){releaseBlock(base);return 0;}
        if(take<b)memset(address(ptr+take),0,b-take);
        maps[i].base=base;maps[i].ptr=ptr;maps[i].len=b;result=ptr;break;
      }
    }
  }else if((shooter==VF5 || shooter==VF5FS || shooter==VF5R) && (IS("strtok")||IS("strtok_r")||IS("strspn")||IS("strcspn"))){
    static U saved;
    B delimiters[256]={0};
    for(U i=0;i<1048576 && !boot.error;i++){
      B c=*address(b+i);if(!c)break;delimiters[c]=1;
    }
    int token=IS("strtok")||IS("strtok_r");
    U p=a;
    if(token && !p)p=IS("strtok")?saved:get(n);
    if(p){
      if(!IS("strcspn"))while(!boot.error && delimiters[*address(p)])p++;
      if(token){
        if(*address(p))result=p;
        while(!boot.error && *address(p) && !delimiters[*address(p)])p++;
        if(*address(p))*address(p++)=0;
        if(IS("strtok"))saved=p;else put(n,p);
      }else{
        if(IS("strcspn"))while(!boot.error && *address(p) && !delimiters[*address(p)])p++;
        result=p-a;
      }
    }
  }else if((shooter==VF5 || shooter==VF5FS || shooter==VF5R) && IS("__dynamic_cast")){
    if(a && glSpan(a,4)){
      U table=get(a);
      if(!glSpan(table-8,8))return 0;
      VfCast cast={a,b,n,0,0,128};
      if(vfVisit(&cast,a+get(table-8),get(table-4),0) && cast.seen)result=cast.found;
    }
  }else if(PAD_GAME && IS("XF86VidModeGetViewPort")){
    put(n,0);put(boot.args[3],0);result=1;
  }else if(PAD_GAME && IS("XF86VidModeGetModeLine")){
    cabinetMode((CAB_SYS+0x60b0),(CAB_SYS+0x60b4));
    put(n,get(CAB_SYS+0x6000));memcpy(address(boot.args[3]),address(CAB_SYS+0x6004),36);result=1;
  }else if(shooter==VT3 && IS("open") && (pathIs(a,"/dev/tts/0") || pathIs(a,"/dev/tts/1"))){
    result=88+(*address(a+9)-'0');
  }else if(shooter==VT3 && (a==88 || a==89) && (IS("read") || IS("write") || IS("tcflush") || IS("close") || IS("fcntl"))){
    // No contactless card inserted. The arcade controls are on JVS.
    result=IS("write")?n:0;
  }else if(shooter==VT3 && IS("select") && (a==89 || a==90)){
    if(b && glSpan(b,12))memset(address(b),0,12);
    result=0;
  }else if(shooter==OR2 && IS("open") && (pathIs(a,"/dev/tts/0") || pathIs(a,"/dev/tts/1"))){
    result=88+(*address(a+9)-'0');
  }else if(shooter==OR2 && (a==88 || a==89) && (IS("read")||IS("write")||IS("ioctl")||
           IS("tcflush")||IS("tcsetattr")||IS("tcgetattr")||IS("fcntl")||IS("close"))){
    static B packet[2][7],status[2]={17,17},used[2],ready[2],busy[2];
    U j=a-88;
    if(IS("write")){
      if(!glSpan(b,n))return 0;
      for(U i=0;i<n;i++){
        packet[j][used[j]++]=*address(b+i);
        if(used[j]==4){
          U cmd=packet[j][0];
          status[j]=cmd==0x81?17:cmd==0xfc && !busy[j]?68:0;
          if(cmd==0xfc)busy[j]=1;
          ready[j]=1;
          if(n!=7)used[j]=0;
        }
        if(used[j]==7)used[j]=0;
      }
      result=n;
    }else if(IS("read") && n && ready[j]){
      *address(b)=status[j];ready[j]=0;result=1;
    }else if(IS("ioctl") && b==0x541b)put(n,ready[j]);
    else if(IS("tcgetattr")){if(!glSpan(b,60))return 0;memset(address(b),0,60);}
  }else if(shooter==OR2 && IS("select") && (a==89||a==90))result=1;
  else if(shooter==OR2 && IS("glutBitmapWidth"))result=10;
  else if(shooter==OR2 && IS("glutBitmapCharacter")){
    if(newRaster){
      float v[16]={0};
      struct {U key;float *dst;} arg={0xb07,v};
      gpu(189,(uint64_t)&arg,0,0,0,0);
      glyphX=(int)v[0];glyphY=(int)VIDEO_H-(int)v[1]-19;
      arg.key=0xb04;gpu(189,(uint64_t)&arg,0,0,0,0);
      glyphColor=0xff000000;
      for(U i=0;i<3;i++)glyphColor|=(U)(v[i]*255+0.5f)<<(16-i*8);
      newRaster=0;
    }
    if(b<128 && glyphCount<4096){
      glyphs[glyphCount].x=glyphX;glyphs[glyphCount].y=glyphY;
      glyphs[glyphCount].color=glyphColor;glyphs[glyphCount++].c=b;
    }
    glyphX+=10;
  }
  else if(PAD_GAME && IS("regexec"))result=cabinetMatch(get(a),b,n,boot.args[3]);
  else if(PAD_GAME && IS("regcomp")){
    U len=length(b);
    if(len>1023)return 0;
    U copy=allocateBlock(len+1);
    if(!copy)return 0;
    memcpy(address(copy),address(b),len+1);put(a,copy);put(a+4,n);
    if(boot.logCount<48)memcpy(boot.log[boot.logCount++],address(copy),len<95?len:95);
  }else if(PAD_GAME && IS("regfree")){releaseBlock(get(a));put(a,0);}
  else if(shooter && (IS("glXQueryServerString")||IS("glXGetClientString"))){
    U key=IS("glXGetClientString")?b:n;
    const char *value=key==1?"NVIDIA Corporation":key==2?"1.3":"GLX_SGIX_fbconfig GLX_SGIX_pbuffer GLX_ARB_get_proc_address GLX_SGI_video_sync";
    result=(CAB_SYS+0xc000)+128*(key&3);
    for(U i=0;i<127;i++)if(!(*address(result+i)=value[i]))break;
  }else if(shooter && (IS("glXIsDirect")||IS("glXCopyContext")))result=1;
  else if(shooter && IS("glXSwapIntervalSGI"))result=0;
  else if(shooter && IS("glXCreateGLXPbufferSGIX")){
    offWidth=n;offHeight=boot.args[3];
    if(!offWidth||!offHeight||offWidth>4096||offHeight>4096)return 0;
    boot.pbuffers++;result=2;
  }else if(shooter && (IS("glXGetFBConfigAttribSGIX")||IS("glXGetConfig"))){
    U value=n==5?1:n==12?24:8;
    if(shooter==LGJ || shooter==LGJSP){
      switch(n){
      case 1:case 4:case 5:case 0x8011:case 0x8012:case 0x8013:value=1;break;
      case 2:value=32;break;
      case 3:case 6:case 7:case 14:case 15:case 16:case 17:case 100000:case 100001:value=0;break;
      case 0x8010:value=7;break; // window, pixmap and pbuffer drawables
      case 0x8016:case 0x8017:value=4096;break;
      case 0x8018:value=4096*4096;break;
      }
    }
    put(boot.args[3],value);
  }else if(shooter && IS("system") && pathIs(a,"touch /var/tmp/atr_init"))rideInitialized=1;
  else if(shooter && IS("system") && pathIs(a,"touch /var/tmp/mwlogo"))mediaLogo=1;
  else if(shooter==VT3 && IS("utime") && pathIs(a,"/var/tmp/warning"))result=0;
  else if(shooter==LGJSP && (IS("utime")||IS("unlink")||IS("remove")||IS("creat")) && pathIs(a,"/var/tmp/seatini")){
    if(IS("utime"))result=seatInitialized?0:~0u;
    else if(IS("creat")){
      seatInitialized=1;
      if(!fileIO("open",&result,sp))return 0;
    }else{
      result=seatInitialized?0:~0u;seatInitialized=0;
    }
  }
  else if(shooter && IS("XQueryPointer")){
    if(n)put(n,1);
    if(boot.args[3])put(boot.args[3],0);
    for(U i=0;i<4;i++){
      U dst=get(sp+20+i*4);
      if(dst)put(dst,((aim[i&1]+10000)*((i&1)?VIDEO_H:VIDEO_W))/20000);
    }
    U mask=get(sp+36);if(mask)put(mask,(keys&16)?256:0);
    result=1;
  }else if(shooter && IS("XLookupString"))result=0;
  else if(shooter && IS("sched_get_priority_max"))result=a?99:0;
  else if(shooter && IS("sched_get_priority_min"))result=a?1:0;
  else if(shooter && (IS("nice")||IS("pthread_cancel")||IS("__res_init")||IS("daemon")))result=0;
  else if(shooter && IS("pthread_cond_timedwait")){
    if(current){
      tasks[current].wake=boot.frames+1;r[0]=110;ip=pop();yieldWorker();return 1;
    }
    result=110;
  }else if(shooter && IS("__ctype_get_mb_cur_max"))result=1;
  // The guest uses the C locale and 32-bit wchar_t for its stream facets.
  else if(shooter && (IS("btowc")||IS("wctob")))result=a<128?a:~0u;
  else if(shooter && IS("towlower"))result=a>='A'&&a<='Z'?a+32:a;
  else if(shooter && IS("towupper"))result=a>='a'&&a<='z'?a-32:a;
  else if(shooter && IS("wctype")){
    const char *classes[]={"upper","lower","alpha","digit","xdigit","space",
                           "print","graph","blank","cntrl","punct","alnum"};
    for(U i=0;i<12;i++)if(pathIs(a,classes[i])){result=1u<<(i^24);break;}
  }else if(shooter && IS("iswctype")){
    U upper=a>='A'&&a<='Z',lower=a>='a'&&a<='z',alpha=upper||lower;
    U digit=a>='0'&&a<='9',alnum=alpha||digit,graph=a>32&&a<127;
    U flags=upper|(lower<<1)|(alpha<<2)|(digit<<3)|
      ((digit||((a|32)>='a'&&(a|32)<='f'))<<4)|((a==32||(a>=9&&a<=13))<<5)|
      ((a>=32&&a<127)<<6)|(graph<<7)|((a==9||a==32)<<8)|((a<32||a==127)<<9)|
      ((graph&&!alnum)<<10)|(alnum<<11);
    result=b&__builtin_bswap32(flags);
  }else if(shooter && (IS("wmemcpy")||IS("wmemmove")||IS("wmemset"))){
    if(n>0x3fffffff || !glSpan(a,n*4) || (!IS("wmemset")&&!glSpan(b,n*4)))return 0;
    result=a;
    if(IS("wmemset")){for(U i=0;i<n;i++)put(a+4*i,b);}
    else if(a>b){while(n){n--;put(a+4*n,get(b+4*n));}}
    else for(U i=0;i<n;i++)put(a+4*i,get(b+4*i));
  }else if(shooter && IS("wmemchr")){
    for(U i=0;i<n && !boot.error;i++)if(get(a+4*i)==b){result=a+4*i;break;}
  }else if(shooter && (IS("wmemcmp")||IS("wcscoll"))){
    for(U i=0;!boot.error && (IS("wcscoll")||i<n);i++){
      int x=get(a+i*4),y=get(b+i*4);
      if(x!=y){result=x<y?-1:1;break;}
      if(!x && IS("wcscoll"))break;
    }
  }else if(shooter && IS("wcslen")){
    while(!boot.error && get(a+4*result))result++;
  }else if(shooter && IS("mbrtowc")){
    if(b){
      if(!n)result=~1u;
      else{
        U ch=*address(b);
        if(ch>=128)result=~0u;
        else{if(a)put(a,ch);result=ch!=0;}
      }
    }
  }else if(shooter && IS("wcrtomb")){
    result=(!a || b<128)?1:~0u;
    if(a && result==1)*address(a)=b;
  }else if(shooter && (IS("__ctype_b_loc")||IS("__ctype_tolower_loc")||IS("__ctype_toupper_loc"))){
    U kind=IS("__ctype_b_loc")?0:IS("__ctype_tolower_loc")?1:2;
    result=(CAB_SYS+0xa000)+kind*2048;put(result,result+528);
    for(U i=0;i<256;i++){
      U lower=i>='a'&&i<='z',upper=i>='A'&&i<='Z',digit=i>='0'&&i<='9',space=i==32||(i>=9&&i<=13);
      if(kind)put(result+528+4*i,kind==1&&upper?i+32:kind==2&&lower?i-32:i);
      else{
        U v=upper*256+lower*512+(upper||lower)*1024+digit*2048+(digit||((i|32)>='a'&&(i|32)<='f'))*4096+space*8192+
            (i>=32&&i<127)*16384+(i>32&&i<127)*32768+(i==9||i==32)+2*(i<32||i==127)+
            4*(i>32&&i<127&&!upper&&!lower&&!digit)+8*(upper||lower||digit);
        *address(result+528+i*2)=v;*address(result+529+i*2)=v>>8;
      }
    }
  }else if((shooter==VF5FS || shooter==VF5R) && IS("readlink")){
    result=~0u;
    if(pathIs(a,"/proc/self/exe") && n){
      U len=n<15?n:15;
      if(!glSpan(b,len))return 0;
      memcpy(address(b),"/home/disk0/vf5",len);result=len;
    }
  }else if((shooter==VF5FS || shooter==VF5R) && IS("strerror_r")){
    result=CAB_SYS+0x7080;memcpy(address(result),"Guest I/O error",16);
  }else if((shooter==VF5FS || shooter==VF5R) && (IS("rmdir") || IS("rename") || IS("creat64")))result=~0u;
  else if(shooter && IS("strerror")){
    result=(CAB_SYS+0x7080);memcpy(address(result),"Guest I/O error",16);
  }else if(shooter && IS("memchr")){
    for(U i=0;i<n;i++){
      if(!glSpan(a+i,4))return 0;
      if(*address(a+i)==(B)b){result=a+i;break;}
    }
  }else if(shooter==VT3 && IS("cgCreateProgram")){
    // SBKX uses Cg source, not the precompiled Jungle programs.
    // Basic compatibility passes for position, vertex color and texture.
    static const char vp[]="!!ARBvp1.0\n"
        "#var float4 _Input.Position : $vin.POSITION : POSITION : 0 : 1\n"
        "#var float2 _Input.TexCoord0 : $vin.TEXCOORD0 : TEXCOORD0 : 0 : 1\n"
        "PARAM m[4] = { state.matrix.projection };\n"
        "DP4 result.position.x, m[0], vertex.position;\nDP4 result.position.y, m[1], vertex.position;\n"
        "DP4 result.position.z, m[2], vertex.position;\nDP4 result.position.w, m[3], vertex.position;\n"
        "MOV result.color, vertex.color;\nMOV result.texcoord[0], vertex.texcoord[0];\nEND\n";
    static const char fx[]="!!ARBvp1.0\n"
        "#var float4x4 g_transform_mat :  : c[0], 4 : -1 : 1\n"
        "PARAM m[4] = {program.local[0..3]};\n"
        "DP4 result.position.x, m[0], vertex.position;\nDP4 result.position.y, m[1], vertex.position;\n"
        "DP4 result.position.z, m[2], vertex.position;\nDP4 result.position.w, m[3], vertex.position;\n"
        "MOV result.color, {1,1,1,1};\nMOV result.texcoord[0], vertex.texcoord[0];\nMOV result.texcoord[1], vertex.texcoord[3];\nEND\n";
    static const char skin2[]=
        "!!ARBvp1.0\n"
        "PARAM m[4] = {program.local[0..3]};\n"
        "PARAM bones[210] = {program.local[4..213]};\n"
        "ADDRESS idx;\n"
        "TEMP p, q, k;\n"
        "MOV p, {0,0,0,1};\n"
        "MUL k.x, vertex.attrib[9].y, {765.03}.x;\n"
        "ARL idx.x, k.x;\n"
        "DP4 q.x, bones[idx.x], vertex.attrib[0];\n"
        "DP4 q.y, bones[idx.x+1], vertex.attrib[0];\n"
        "DP4 q.z, bones[idx.x+2], vertex.attrib[0];\n"
        "MAD p.xyz, q, vertex.attrib[9].z, p;\n"
        "MUL k.x, vertex.attrib[9].w, {765.03}.x;\n"
        "ARL idx.x, k.x;\n"
        "DP4 q.x, bones[idx.x], vertex.attrib[0];\n"
        "DP4 q.y, bones[idx.x+1], vertex.attrib[0];\n"
        "DP4 q.z, bones[idx.x+2], vertex.attrib[0];\n"
        "MAD p.xyz, q, vertex.attrib[9].x, p;\n"
        "DP4 result.position.x, m[0], p;\n"
        "DP4 result.position.y, m[1], p;\n"
        "DP4 result.position.z, m[2], p;\n"
        "DP4 result.position.w, m[3], p;\n"
        "MOV result.color, {1,1,1,1};\n"
        "MOV result.texcoord[0], vertex.attrib[8];\n"
        "END\n";
    static const char skin4[]=
        "!!ARBvp1.0\n"
        "PARAM m[4] = {program.local[0..3]};\n"
        "PARAM bones[210] = {program.local[4..213]};\n"
        "ADDRESS idx;\n"
        "TEMP p, q, k;\n"
        "MOV p, {0,0,0,1};\n"
        "MUL k.x, vertex.attrib[9].y, {765.03}.x;\n"
        "ARL idx.x, k.x;\n"
        "DP4 q.x, bones[idx.x], vertex.attrib[0];\n"
        "DP4 q.y, bones[idx.x+1], vertex.attrib[0];\n"
        "DP4 q.z, bones[idx.x+2], vertex.attrib[0];\n"
        "MAD p.xyz, q, vertex.attrib[9].z, p;\n"
        "MUL k.x, vertex.attrib[9].w, {765.03}.x;\n"
        "ARL idx.x, k.x;\n"
        "DP4 q.x, bones[idx.x], vertex.attrib[0];\n"
        "DP4 q.y, bones[idx.x+1], vertex.attrib[0];\n"
        "DP4 q.z, bones[idx.x+2], vertex.attrib[0];\n"
        "MAD p.xyz, q, vertex.attrib[9].x, p;\n"
        "MUL k.x, vertex.attrib[10].y, {765.03}.x;\n"
        "ARL idx.x, k.x;\n"
        "DP4 q.x, bones[idx.x], vertex.attrib[0];\n"
        "DP4 q.y, bones[idx.x+1], vertex.attrib[0];\n"
        "DP4 q.z, bones[idx.x+2], vertex.attrib[0];\n"
        "MAD p.xyz, q, vertex.attrib[10].z, p;\n"
        "MUL k.x, vertex.attrib[10].w, {765.03}.x;\n"
        "ARL idx.x, k.x;\n"
        "DP4 q.x, bones[idx.x], vertex.attrib[0];\n"
        "DP4 q.y, bones[idx.x+1], vertex.attrib[0];\n"
        "DP4 q.z, bones[idx.x+2], vertex.attrib[0];\n"
        "MAD p.xyz, q, vertex.attrib[10].x, p;\n"
        "DP4 result.position.x, m[0], p;\n"
        "DP4 result.position.y, m[1], p;\n"
        "DP4 result.position.z, m[2], p;\n"
        "DP4 result.position.w, m[3], p;\n"
        "MOV result.color, {1,1,1,1};\n"
        "MOV result.texcoord[0], vertex.attrib[8];\n"
        "END\n";
    static const char fp[]="!!ARBfp1.0\nTEMP c;\nTEX c, fragment.texcoord[0], texture[0], 2D;\n"
        "MUL result.color, c, fragment.color;\nEND\n";
    U profile=boot.args[3];
    if(profile!=6150 && profile!=7000)return 0;
    static const char quad[]="!!ARBvp1.0\nMOV result.position, vertex.position;\n"
        "MOV result.color, {1,1,1,1};\nMAD result.texcoord[0], vertex.position, {0.5,0.5,0,0}, {0.5,0.5,0,1};\nEND\n";
    int scene=get(sp)==0x81aec35 && profile==6150;
    int post=scene && gsFind(address(n),address(n)+length(n),"g_off") && !gsFind(address(n),address(n)+length(n),"g_transform_mat");
    const B *src=address(n),*end=src+length(n);
    int weights=scene && !post ? (gsFind(src,end,"VERTEX_BLEND (4)")?4:gsFind(src,end,"VERTEX_BLEND (2)")?2:0):0;
    const char *program=weights==4?skin4:weights==2?skin2:post?quad:scene?fx:profile==6150?vp:fp;
    // SBKX stage surfaces can use an illumination map without any
    // diffuse texture. Never reuse the previous material's atlas.
    char material[512];
    if(get(sp)==0x81aec35 && profile==7000 && gsFind(src,end,"g_diffuse_color")){
      const char *parts[]={
        "!!ARBfp1.0\nTEMP c,t;\nMOV c, program.local[0];\n",
        gsFind(src,end,"DIFFUSE_MAP (1)")?
          (gsFind(src,end,"DIFFUSE_MAP_UV_1 (1)")?
          "TEX t, fragment.texcoord[1], texture[0], 2D;\nMUL c,c,t;\n":
          "TEX t, fragment.texcoord[0], texture[0], 2D;\nMUL c,c,t;\n"):"",
        gsFind(src,end,"ILLUMINATION_MAP (1)")?
          (gsFind(src,end,"ILLUMINATION_MAP_UV_1 (1)")?
          "TEX t, fragment.texcoord[1], texture[1], 2D;\nMUL c.xyz,c,t;\n":
          "TEX t, fragment.texcoord[0], texture[1], 2D;\nMUL c.xyz,c,t;\n"):"",
        "MOV result.color,c;\nEND\n"};
      U k=0;
      for(U i=0;i<4;i++)for(const char *t=parts[i];*t;t++)material[k++]=*t;
      material[k]=0;program=material;
    }
    U size=1;while(program[size-1])size++;
    result=allocateBlock(size);
    if(!result)return 0;
    memcpy(address(result),program,size);
  }else if(shooter==VT3 && IS("cgIsProgramCompiled"))result=a!=0;
  else if(shooter==VT3 && IS("cgGetProgramString"))result=a;
  else if(shooter==VT3 && IS("cgDestroyProgram")){if(a)releaseBlock(a);}
  else if((shooter==LGJ || shooter==LGJSP) && IS("cgCreateProgram")){
    // Both Jungle releases include ARB programs alongside the Cg sources.
    // Expose the matching ZIP entry as a guest-owned program string.
    char path[136];U len=0;
    const char *src=boot.path;
    if(prefix(src,"/home/disk0/"))src+=12;
    else if(src[0]=='.' && src[1]=='/')src+=2;
    else if(*src=='/')src++;
    while(len<127 && src[len]){path[len]=src[len];len++;}
    if(len<4 || len==127 || !same(src+len-3,".cg"))return 0;
    memcpy(path+len-3,".asm_gl",8);
    U id=lookupEntry(path);
    if(!id)return 0;
    U size=entries[id-1].size;
    if(size<10 || size>1048576)return 0;
    result=allocateBlock(size+1);
    if(!result || !readEntry(id,0,address(result),size))return 0;
    *address(result+size)=0;
  }else if((shooter==LGJ || shooter==LGJSP) && IS("cgGetProgramString"))result=a;
  else if((shooter==LGJ || shooter==LGJSP) && IS("cgDestroyProgram"))releaseBlock(a);
  else if(shooter==VT3 && IS("cgGLGetLatestProfile"))result=a==8?6150:a==9?7000:6145;
  else if(shooter==VT3 && IS("cgGLSetOptimalOptions")){}
  else if(shooter==VT3 && IS("cgGLIsProfileSupported"))result=a==6150 || a==7000;
  else if(shooter==VT3 && IS("cgGetProfileString")){
    result=CAB_SYS+(a==6150?0x7560:0x7570);
    memcpy(address(result),a==6150?"arbvp1":"arbfp1",7);
  }
  else if(shooter && IS("cgGLIsProfileSupported"))
    result=(shooter==LGJ || shooter==LGJSP) && (a==6150 || a==7000 || (a>=7007 && a<=7009));
  else if(shooter && (IS("cgSetErrorCallback")||IS("cgGetError")||IS("cgDestroyContext"))){}
  else if(shooter && (IS("cgCreateContext")||IS("cgIsContext")))result=1;
  else if((shooter==LGJSP||shooter==HOTD4SP) && IS("open") && pathIs(a,"/dev/ttyS0"))result=RIDE;
  else if(shooter && a==RIDE && (IS("read")||IS("write")))result=rideIO(IS("write"),b,n);
  else if(shooter && a==RIDE && (IS("tcflush")||IS("close")||IS("fcntl")||IS("ioctl"))){
    if(IS("ioctl") && b==0x541b && n)put(n,22-ridePos);
  }else if(shooter && IS("select") && a==RIDE+1)result=1;
  else if(shooter && IS("realpath")){
    U pos=0;result=b?b:allocateBlock(4096);
    if(!result || !glSpan(result,256))return 0;
    if(*address(a)!='/'){
      memcpy(address(result),"/usr/lib/boot/",14);pos=14;
      if(*address(a)=='.'&&*address(a+1)=='/')a+=2;
    }
    if(*address(a)=='.'&&!*address(a+1)){if(pos)pos--;}
    else for(;pos<255 && *address(a);pos++,a++)*address(result+pos)=*address(a);
    *address(result+pos)=0;
  }else if(shooter==HOTDEX && IS("_ZN17CriSmpSoundOutput6CreateEv")){
    result=(CAB_SYS+0x8000);put(result,result+32);
    for(U j=0;j<8;j++)put(result+32+j*4,0xffffff60+j*4);
  }else if(shooter==HOTDEX && IS("PSMALSA_Create"))result=(CAB_SYS+0x8100);
  else if(shooter==HOTDEX && IS("PSMALSA_SetNotifyCallback")){psmCallback=b;psmContext=n;}
  else if(shooter==HOTDEX && IS("PSMALSA_ExecuteMain") && psmCallback && psmFrame!=boot.frames){
    psmFrame=boot.frames;
    for(U j=0;j<6;j++)put(EX_PLANES+4*j,EX_PCM+2048*j);
    memset(address(EX_PCM),0,6*2048);
    push(800);push(EX_PLANES);push(6);push(psmContext);push(0xffffff48);
    ip=psmCallback;return 1;
  }
  else if(shooter==HOTDEX && (IS("PSMALSA_Start")||IS("PSMALSA_Stop")||IS("PSMALSA_Destroy")||IS("PSMALSA_ExecuteMain"))){}
  else if(shooter && (IS("__register_frame_info_bases")||IS("__deregister_frame_info_bases")||
        IS("dlclose")||IS("XLockDisplay")||IS("XUnlockDisplay")||IS("XSetErrorHandler")||
        IS("XGrabKeyboard")||IS("pthread_mutex_trylock")||IS("pthread_key_delete")||
        IS("cfmakeraw")||IS("cfsetispeed")||IS("cfsetospeed")||IS("cfsetspeed")||
        IS("cfgetispeed")||IS("cfgetospeed"))){}
  else if(shooter && (IS("tcgetattr")||IS("tcsetattr")||IS("tcdrain"))){
    if(a==~0u)result=~0u;
    else if(IS("tcgetattr") && glSpan(b,60))memset(address(b),0,60);
  }else if(shooter && IS("write") && a<=2)result=n;
  else if(shooter && (IS("fputc")||IS("fputs")||IS("vfprintf")))result=IS("fputc")?a:0;
  else if(shooter && (IS("getpid")||IS("XInitThreads")||IS("XInternAtom")||IS("XSetWMProtocols")||
          IS("XStoreName")||IS("XSetWMProperties")||IS("XParseColor")||IS("XCreatePixmapFromBitmapData")||
          IS("XFreeCursor")||IS("XSetCloseDownMode")||IS("XAutoRepeatOn")||IS("XStringListToTextProperty")))result=1;
  else if(shooter && IS("XKeysymToKeycode"))result=b&255;
  else if(shooter && IS("pthread_equal"))result=a==b;
  else if(shooter && IS("pthread_key_create")){
    static U key;if(key>=32)return 0;put(a,key++);
  }else if(shooter && (IS("pthread_setspecific")||IS("pthread_getspecific"))){
    static U tls[12][32];if(a>=32)return 0;
    if(IS("pthread_setspecific"))tls[current][a]=b;else result=tls[current][a];
  }else if(shooter && IS("posix_memalign")){
    if(!b || b>65536 || (b&(b-1)) || n>sizeof image-b)return 0;
    U ptr=allocateBlock(n+b);put(a,(ptr+b-1)&~(b-1));
  }else if(shooter && IS("memalign")){
    if(!a || a>65536 || (a&(a-1)) || b>sizeof image-a)return 0;
    result=(allocateBlock(b+a)+a-1)&~(a-1);
  }else if(shooter && IS("getcwd")){
    const char *dir=shooter==HOTDEX?"/usr/lib/boot":shooter==HOTD4SP?"/home/disk0/elf":"/home/disk0";
    U len=1;while(dir[len-1])len++;
    if(b<len || !glSpan(a,len))return 0;
    memcpy(address(a),dir,len);result=a;
  }else if(shooter && IS("setlocale")){
    result=(CAB_SYS+0x7000);put(result,67);
  }else if(shooter && IS("strdup")){
    U size=0;while(size<65535 && *address(a+size))size++;
    result=allocateBlock(size+1);memcpy(address(result),address(a),size+1);
  }else if(shooter && (IS("mkdir")||IS("creat")||IS("unlink")||IS("remove")||IS("fork")))result=~0u;
  else if(shooter==VF5FS && (IS("crc32") || IS("adler32"))){
    extern U guestChecksum(U,U,B*,U);
    if(b && !glSpan(b,n))return 0;
    result=guestChecksum(IS("crc32"),a,b?address(b):0,n);
  }else if(shooter==VF5FS && (IS("inflateInit_") || IS("inflateInit2_") || IS("deflateInit_") ||
          IS("deflateInit2_") || IS("inflate") || IS("deflate") || IS("inflateEnd") || IS("deflateEnd"))){
    extern int guestCodec(U,U,U,U,U,U,U,U*,B*,B*);
    int enc=name[0]=='d',ext=IS("deflateInit2_")||IS("inflateInit2_");
    U op=ext||IS("inflateInit_")||IS("deflateInit_")?0:IS("inflateEnd")||IS("deflateEnd")?2:1;
    if(!a || !glSpan(a,56))return 0;
    U fields[14];memcpy(fields,address(a),56);
    if(op==1 && ((fields[1]&&!glSpan(fields[0],fields[1])) || !glSpan(fields[3],fields[4])))return 0;
    result=guestCodec(a,op,enc,b,ext?(enc?boot.args[3]:b):15,ext&&enc?boot.args[4]:8,
        ext&&enc?get(sp+24):0,fields,op==1 && fields[1]?address(fields[0]):0,op==1?address(fields[3]):0);
    memcpy(address(a),fields,56);
  }
  else if(ghost && (IS("inflateInit2_")||IS("inflate")||IS("inflateEnd"))){
    if(!gsZlib(a,b,IS("inflateInit2_"),IS("inflateEnd"),&result))return 0;
  }else if((rambo || shooter==VT3 || shooter==VF5R || shooter==VF5 || shooter==VF5FS) && name[0]=='_' && name[1]=='Z' && streamIO(name,&result)){}
  else if((rambo||ghost||shooter) && IS("_ZNSt15_List_node_base4hookEPS_")){
    U prev=get(b+4);
    put(a,b);put(a+4,prev);put(prev,a);put(b+4,a);
  }else if((shooter==VF5FS || shooter==VF5R) && IS("_ZNSt15_List_node_base8transferEPS_S0_")){
    if(a!=n && b!=n && a!=b){
      U before=get(b+4),tail=get(n+4),prev=get(a+4);
      put(before,n);put(n+4,before);put(prev,b);put(b+4,prev);put(tail,a);put(a+4,tail);
    }
  }else if((shooter==VF5FS || shooter==VF5R) && IS("_ZNSt15_List_node_base4swapERS_S0_")){
    if(a!=b){
      U x=get(a),y=get(a+4),z=get(b),w=get(b+4);
      if(z==b){put(a,a);put(a+4,a);}
      else{put(a,z);put(a+4,w);put(z+4,a);put(w,a);}
      if(x==a){put(b,b);put(b+4,b);}
      else{put(b,x);put(b+4,y);put(x+4,b);put(y,b);}
    }
  }else if((rambo||ghost||shooter) && IS("_ZNSt15_List_node_base6unhookEv")){
    U next=get(a),prev=get(a+4);
    put(next+4,prev);put(prev,next);
  }else if(PAD_GAME && IS("_ZNSbIwSt11char_traitsIwESaIwEEC1EPKwRKS1_")){
    U len=0;
    while(len<262144 && !boot.error && get(b+4*len))len++;
    if(boot.error || len==262144 || !glSpan(b,len*4+4))return 0;
    U p=allocateBlock(len*4+16);if(!p)return 0;
    put(p,len);put(p+4,len);put(p+8,0);
    memcpy(address(p+12),address(b),len*4+4);put(a,p+12);result=a;
  }else if(PAD_GAME && IS("_ZNSbIwSt11char_traitsIwESaIwEEC1ERKS2_")){
    U len=strsize(b),src=get(b);
    if(len>262144 || !glSpan(src,len*4+4))return 0;
    U p=allocateBlock(len*4+16);if(!p)return 0;
    put(p,len);put(p+4,len);put(p+8,0);
    memcpy(address(p+12),address(src),len*4+4);put(a,p+12);result=a;
  }else if(PAD_GAME && IS("_ZNSbIwSt11char_traitsIwESaIwEE4_Rep10_M_destroyERKS1_")){
    releaseBlock(a);
  }else if(PAD_GAME && IS("_ZNKSbIwSt11char_traitsIwESaIwEE7compareEPKw")){
    U p=get(a),len=strsize(a);
    if(len>262144)return 0;
    for(U i=0;i<=len;i++){
      U x=i<len?get(p+i*4):0,y=get(b+i*4);
      if(x!=y || i==len){result=x<y?~0u:x>y?1:0;break;}
    }
  }else if(PAD_GAME && IS("_ZNSbIwSt11char_traitsIwESaIwEED1Ev")){
    put(a,0);
  }else if(PAD_GAME && IS("iswspace")){
    result=a==32 || (a>=9 && a<=13) || a==0x3000;
  }else if(PAD_GAME && IS("_ZNSt6localeC1Ev")){
    put(a,CAB_SYS+0x75a0);result=a;
  }else if(PAD_GAME && IS("_ZNSbIwSt11char_traitsIwESaIwEE9_M_mutateEjjj")){
    U src=get(a),len=strsize(a),insert=boot.args[3];
    if(b>len || n>len-b || insert>262144 || len>262144 || !glSpan(src,4*len+4))return 0;
    U size=len-n+insert,p=allocateBlock(4*size+16);
    if(!p)return 0;
    put(p,size);put(p+4,size);put(p+8,0);
    memcpy(address(p+12),address(src),4*b);
    memcpy(address(p+12+4*(b+insert)),address(src+4*(b+n)),4*(len-b-n));
    put(p+12+4*size,0);put(a,p+12);
  }else if((rambo||ghost||shooter) && IS("_ZNSs9_M_mutateEjjj")){
    U src=get(a),len=strsize(a),insert=boot.args[3];
    if(b>len || n>len-b || insert>1048576 || len>1048576){
      boot.glArg=src;boot.glRet=len;return 0;
    }
    if(shooter==VF5FS || shooter==VF5R){
      U size=len-n+insert,cap=get(src-8),refs=get(src-4);
      if(!glSpan(src,len+1))return 0;
      if((int)refs<=0 && size<=cap && src!=(shooter==VF5R?0x89a6d74:0x8bb24f4) && cap<=2097152 && glSpan(src,cap+1)){
        if(insert>n)for(U i=len;i>b+n;i--)*address(src+i-1-n+insert)=*address(src+i-1);
        if(insert<n)for(U i=b+n;i<len;i++)*address(src+i-n+insert)=*address(src+i);
        put(src-12,size);put(src-4,0);*address(src+size)=0;ip=pop();return 1;
      }
      U capacity=size;
      if(size>cap && cap<1048576 && size<cap*2)capacity=cap*2;
      U ptr=allocateBlock(capacity+13);if(!ptr)return 0;
      put(ptr,size);put(ptr+4,capacity);put(ptr+8,0);
      memcpy(address(ptr+12),address(src),b);
      memcpy(address(ptr+12+b+insert),address(src+b+n),len-b-n);
      *address(ptr+12+size)=0;put(a,ptr+12);
      if(src!=(shooter==VF5R?0x89a6d74:0x8bb24f4)){
        if((int)refs>0)put(src-4,refs-1);
        else releaseBlock(src-12);
      }
      ip=pop();return 1;
    }
    U size=len-n+insert,p=allocateBlock(size+13);
    if(!p||!glSpan(src,len))return 0;
    put(p,size);put(p+4,size);put(p+8,0);
    memcpy(address(p+12),address(src),b);
    memcpy(address(p+12+b+insert),address(src+b+n),len-b-n);
    *address(p+12+size)=0;put(a,p+12);
  }else if((rambo||ghost||shooter) && IS("_ZNSs4_Rep9_S_createEjjRKSaIcE")){
    if(a>1048576)return 0;
    result=allocateBlock(a+13);
    if(!result)return 0;
    put(result,0);put(result+4,a);put(result+8,0);
  }else if((rambo||ghost||shooter) && IS("_ZN9__gnu_cxx18__exchange_and_addEPVii")){
    result=get(a);put(a,result+b);
  }else if((rambo||ghost||shooter) && IS("_ZNSsC1EPKcRKSaIcE")){
    assign(a,b,length(b),0);result=a;
  }else if((rambo||ghost||shooter) && IS("_ZNSsC1IPcEET_S1_RKSaIcE")){
    if(n<b)return 0;
    assign(a,b,n-b,0);result=a;
  }else if((rambo||ghost||shooter) && prefix(name,"_ZSt28_Rb_tree_rebalance_for_erase")){
    result=rbErase(a,b);
  }else if((rambo||ghost||shooter) && prefix(name,"_ZSt29_Rb_tree_insert_and_rebalance")){
    rbInsert(a&255,b,n,boot.args[3]);
  }else if((rambo||ghost||shooter) && prefix(name,"_ZSt18_Rb_tree_increment"))result=rbNext(a,12);
  else if((rambo||ghost||shooter) && prefix(name,"_ZSt18_Rb_tree_decrement"))result=rbNext(a,8);
  else if((rambo||ghost||shooter) && IS("sched_getaffinity")){
    if(b<4 || b>4096 || !glSpan(n,b))return 0;
    memset(address(n),0,b);put(n,3);
  }else if((rambo||ghost||shooter) && IS("sched_setaffinity")){
    // Guest affinity has no effect on the single host interpreter.
  }else if(rambo && IS("clock")){
    result=(U)((uint64_t)boot.frames*1000000/60)+(boot.steps-frameStartSteps)/3001;
  }else if((shooter==VF5FS || shooter==VF5R) && IS("nanosleep")){
    if(!glSpan(a,8))return 0;
    U sec=get(a),ns=get(a+4);
    if(sec>0x7fffffff || ns>=1000000000){put(CAB_SYS+0x800,22);result=~0u;}
    else if(current){
      uint64_t ticks=60ull*sec+(60ull*ns+999999999)/1000000000;
      tasks[current].wake=boot.frames+(ticks>0x7fffffff?0x7fffffffu:(U)ticks);
      r[0]=0;ip=pop();yieldWorker();return 1;
    }else if(sec||ns)polling=1;
  }else if ((IS("usleep") || (shooter && (IS("sched_yield") || ((shooter==VF5FS || shooter==VF5R) && IS("pthread_yield")))) || (ghost && (IS("alcProcessContext") || IS("nanosleep")))) && current) {
    r[0] = 0;
    ip = pop();
    tasks[current].wake=boot.frames+1+(IS("usleep")?(U)((uint64_t)a*60/1000000):0);
    yieldWorker();
    return 1;
  } else if (IS("gettimeofday")) {
    boot.timers++;
    // Bound interpolation to one 60 Hz period even at the 50M step cap.
    uint64_t us = (uint64_t)boot.frames * 1000000 / 60 + (boot.steps-frameStartSteps)/3001;
    if(rambo||ghost||shooter){
      if(framePolls<49997000)framePolls+=3000;else polling=1;
      U steps=boot.steps-frameStartSteps;
      us=(uint64_t)boot.frames*1000000/60+(steps>framePolls?steps:framePolls)/3001;
    }
    // GLUT completes a swap at the next retrace. The idle callback
    // observes that boundary before the next FrameAdvance.
    if(ghost && !current && ghostSwapped){
      us=(uint64_t)(boot.frames+1)*1000000/60+framePolls/3001;
    }
    put(a, us / 1000000);
    put(a + 4, us % 1000000);
    if(ghost && current && (polling || (boot.ret==0x8171ab7 && framePolls>=384000))){
      tasks[current].wake=boot.frames+1;
      r[0]=0;ip=pop();yieldWorker();polling=0;
      return 1;
    }
  } else if (IS("glutDisplayFunc"))
    boot.display = a;
  else if (IS("glutIdleFunc"))
    boot.idle = a;
  else if (IS("glutInitWindowSize")) {
    boot.width = a;
    boot.height = b;
  } else if(IS("glXGetProcAddressARB")||IS("glXGetProcAddress")){
    result=glProc(a);
  } else if(IS("glutGameModeString")){
    boot.width=VIDEO_W; boot.height=VIDEO_H;

  } else if(IS("glutGameModeGet")){
    result=a==2?VIDEO_W:a==3?VIDEO_H:a==4?32:a==5?60:1;
  } else if (IS("glutCreateWindow")||IS("glutEnterGameMode")) {
    if (!makeScreen())
      return 0;
    result = 1;
  } else if (IS("glutReshapeFunc"))
    reshape = a;
  else if(PAD_GAME && (IS("glutMainLoopEvent") || IS("unsetenv") || IS("sync") ||
          IS("openlog") || IS("closelog") || IS("syslog") || IS("perror") ||
          IS("setrlimit") || IS("glutLeaveGameMode") || IS("glutGetModifiers") ||
          IS("mtrace") || IS("muntrace") || IS("umask") || IS("chmod"))){}
  else if(PAD_GAME && IS("getpagesize"))result=4096;
  else if(PAD_GAME && IS("chdir"))result=pathIs(a,".") || pathIs(a,"/home/disk0")?0:~0u;
  else if(PAD_GAME && IS("inet_aton")){
    U addr=0,part=0,shift=0;
    for(U i=0;i<16;i++){
      B ch=*address(a+i);
      if(ch>='0'&&ch<='9'){part=part*10+ch-'0';if(part>255)break;}
      else if(ch=='.'||!ch || (shooter==VF5 && ch<=32)){
        if(ch<=32)ch=0;
        addr|=part<<shift;part=0;
        if(!ch){if(shift==24){put(b,addr);result=1;}break;}
        if(shift==24)break;
        shift+=8;
      }else break;
    }
  }
  else if (IS("glutInit") || IS("glutInitDisplayMode") ||
           IS("glutInitWindowPosition") || IS("glutKeyboardFunc") ||
           IS("glutKeyboardUpFunc") || IS("glutSpecialFunc") ||
           IS("glutSpecialUpFunc") || IS("glutMouseFunc") ||
           IS("glutMotionFunc") || IS("glutJoystickFunc")) {
  } else if (IS("malloc") || IS("realloc") || IS("_Znaj") || ((shooter==VF5FS || shooter==VF5R) && IS("_ZnwjRKSt9nothrow_t")) || IS("calloc")) {
    U len = IS("calloc") ? a * b : IS("realloc") ? b : a;
    if(IS("calloc") && b && len/b!=a){boot.error=1;return 1;}
    result=allocateBlock(len);
    if(!result)return 1;
    if(IS("realloc")&&a){
      U i=findBlock(a);
      if(i==blockCount||blocks[i].addr!=a||!blocks[i].used)return 0;
      U prev=blocks[i].used;
      memcpy(address(result),address(a),len<prev?len:prev);
      releaseBlock(a);
    }
  } else if (IS("free") || IS("_ZdlPv") || ((shooter==VF5FS || shooter==VF5R) && IS("_ZdlPvRKSt9nothrow_t")) || IS("_ZdaPv") ||
             IS("_ZNSt24__default_alloc_templateILb1ELi0EE10deallocateEPvj")) {
    releaseBlock(a);
  }else if(gunGame && IS("sem_open")){
    static char names[32][64];
    static U handles[32];
    U len=length(a);
    if(!len || len>=64 || boot.error)return 0;
    for(U i=0;i<32;i++){
      if(handles[i] && !pathIs(a,names[i]))continue;
      if(!handles[i]){
        if(!(b&64)){result=~0u;break;}
        for(U j=0;j<len;j++)names[i][j]=*address(a+j);
        handles[i]=allocateBlock(16);
        put(handles[i],boot.args[3]);
      }
      result=handles[i];break;
    }
    if(!result)return 0;
  }else if(gunGame && IS("sem_close")){
    result=0;
  } else if (IS("sem_init")){
    put(a,n);
    // Ghost starts the gun worker before initializing its two semaphores.
    if(ghost && n)for(U i=1;i<=created;i++)if(tasks[i].wait==a){
      tasks[i].wait=0;tasks[i].wake=boot.frames+1;put(a,n-1);break;
    }
  }else if (IS("sem_post")){
    if(ghost||shooter)for(U i=1;i<=created;i++)if(tasks[i].wait==a){
      tasks[i].wait=0;r[0]=0;ip=pop();resumeWorker(i);
      return 1;
    }
    put(a, get(a) + 1);
  }else if (IS("sem_wait")) {
    if((ghost||shooter) && current && !get(a)){
      tasks[current].wait=a;r[0]=0;ip=pop();yieldWorker();
      return 1;
    }
    if (!get(a))
      return 0;
    put(a, get(a) - 1);
  } else if((shooter==LGJ || shooter==LGJSP || shooter==VT3) && IS("getenv") &&
            (pathIs(a,"TEA_DIR") || pathIs(a,"GLIBCPP_FORCE_NEW") || pathIs(a,"LD_LIBRARY_PATH"))){
    const char *env=pathIs(a,"TEA_DIR")?"/home/disk0":pathIs(a,"GLIBCPP_FORCE_NEW")?"1":
                    "/home/disk0/:/usr/local/ssound/final1.5/lib";
    result=(CAB_SYS+0x7500)+(pathIs(a,"TEA_DIR")?0:pathIs(a,"GLIBCPP_FORCE_NEW")?64:128);
    U i=0;do{*address(result+i)=env[i];}while(env[i++]);
  } else if (gunGame && IS("getenv") && pathIs(a,"__GL_SYNC_TO_VBLANK")){
    result=(ghost?0xaec3000:rambo||shooter?(CAB_SYS+0x3000):0xa7d3000);
    put(result,'1');
  } else if(ghost && IS("sigfillset")){
    if(!glSpan(a,128))return 0;
    memset(address(a),255,128);
  } else if(ghost && (IS("sigaction")||IS("alarm")||IS("nanosleep")||IS("clearerr"))){
  } else if(ghost && IS("sysconf")){
    result=a==30?4096:1;
  } else if(ghost && IS("pthread_getschedparam")){
    put(b,0);put(n,0);
  } else if(ghost && (IS("pthread_setschedparam")||IS("pthread_attr_setschedparam")||
           IS("pthread_attr_setschedpolicy")||IS("pthread_attr_init")||IS("pthread_attr_destroy"))){
  } else if(ghost && prefix(name,"al") && gsAL(name,&result)){
  } else if(ghost && (IS("alcOpenDevice")||IS("alcCreateContext")||IS("alcMakeContextCurrent")||IS("alcCloseDevice"))){
    result=1;
  } else if(ghost && (IS("alcGetError")||IS("alcProcessContext")||IS("alcDestroyContext")||
      IS("alGetError")||IS("alListener3f")||IS("alListenerfv")||IS("alSource3f")||IS("alSourcefv"))){
  } else if(shooter && shooter!=HOTDEX && IS("dlopen")){
    // Match the pinned loader's single-function libkswapapi.so in memory.
    if(a){
      U start=a;
      for(U i=0;i<256 && *address(a+i);i++)if(*address(a+i)=='/')start=a+i+1;
      if(pathIs(start,"libkswapapi.so"))result=0x4b53;
    }
  } else if(shooter && a==0x4b53 && IS("dlsym")){
    if(pathIs(b,"kswap_collect"))result=0xffffff44;
  } else if(ghost && IS("dlopen")){
    result=pathIs(a,"./snd_util.so") && loadGhostSound()?1:0;
  } else if((ghost || shooter) && IS("dlerror")){
    result=0;
  } else if(ghost && IS("dlsym")){
    if(a==1)result=pathIs(b,"sndoutputInit")?0xffffff50:
      pathIs(b,"sndoutputExec")?0xffffff54:pathIs(b,"sndoutputDestroy")?0xffffff58:guestSoundSymbol(b);
  } else if (IS("setenv") ||
             IS("getenv") || IS("dlopen") || IS("iopl") || IS("usleep") ||
             IS("kswap_collect") || (IS("sched_yield") || ((shooter==VF5FS || shooter==VF5R) && IS("pthread_yield"))) || IS("sleep") || IS("signal") || IS("pthread_mutex_init") ||
             IS("pthread_mutex_lock") || IS("pthread_mutex_unlock") ||
             IS("pthread_mutex_destroy") || IS("pthread_mutexattr_init") ||
             IS("pthread_mutexattr_settype") ||
             IS("pthread_mutexattr_destroy")) {
  } else if(IS("sinhf")||IS("coshf")||IS("tanhf")||IS("hypot")){
    double x=fl(a);
    top=(top-1)&7;
    if(IS("hypot")){
      x=read64(sp+4);double y=read64(sp+12);
      fp[top]=__builtin_sqrt(x*x+y*y);
    }else fp[top]=IS("sinhf")?(exponential(x)-exponential(-x))*0.5:
                  IS("coshf")?(exponential(x)+exponential(-x))*0.5:
                  1-2/(exponential(2*x)+1);
  }else if(PAD_GAME && IS("mktime")){
    U y=get(a+20)+1900,mo=get(a+16),day=get(a+12);
    if(y<1970 || y>2106 || mo>=12 || !day || day>31)result=~0u;
    else{
      U days=0;
      for(U i=1970;i<y;i++)days+=365+(!(i%4)&&(i%100||!(i%400)));
      U months[]={31,28+(!(y%4)&&(y%100||!(y%400))),31,30,31,30,31,31,30,31,30,31};
      for(U i=0;i<mo;i++)day+=months[i];
      put(a+28,day-1);days+=day-1;put(a+24,(days+4)%7);put(a+32,0);
      result=days*86400+get(a+8)*3600+get(a+4)*60+get(a);
    }
  }else if(PAD_GAME && IS("difftime")){
    top=(top-1)&7;fp[top]=(double)(int)a-(double)(int)b;
  }else if(PAD_GAME && IS("strftime")){
    U tm=boot.args[3],i=0;
    if(!b || !glSpan(a,b))return 0;
    while(*address(n) && i<b){
      U c=*address(n++);
      if(c!='%'){*address(a+i++)=c;continue;}
      c=*address(n++);
      if(c=='%'){*address(a+i++)=c;continue;}
      U width=c=='Y'?4:2,v;
      if(c=='Y')v=get(tm+20)+1900;
      else if(c=='m')v=get(tm+16)+1;
      else if(c=='d')v=get(tm+12);
      else if(c=='H')v=get(tm+8);
      else if(c=='M')v=get(tm+4);
      else if(c=='S')v=get(tm);
      else return 0;
      if(width>=b-i){i=b;break;}
      i+=width;
      for(U j=1;j<=width;j++){*address(a+i-j)='0'+v%10;v/=10;}
    }
    if(i<b){*address(a+i)=0;result=i;}
  }else if(IS("localtime")||IS("localtime_r")||IS("gmtime_r")){
    U tm=(ghost?0xaec5200:rambo||shooter?(CAB_SYS+0x5200):0xa7d5200);
    if(!IS("localtime"))tm=b;
    U t=get(a),days=t/86400,y=1970,mo=0;
    put(tm,t%60);put(tm+4,t/60%60);put(tm+8,t/3600%24);
    put(tm+24,(days+4)%7);
    for(;;y++){
      U year=365+(!(y%4)&&(y%100||!(y%400)));
      if(days<year)break;
      days-=year;
    }
    U months[]={31,28+(!(y%4)&&(y%100||!(y%400))),31,30,31,30,31,31,30,31,30,31};
    put(tm+28,days);
    while(mo<11&&days>=months[mo])days-=months[mo++];
    put(tm+12,days+1);put(tm+16,mo);put(tm+20,y-1900);result=tm;
  } else if(IS("atof")||IS("__strtod_internal")||((shooter==VF5FS || shooter==VF5R) && IS("__strtof_internal"))){
    U p=a;
    while(*address(p)==' '||*address(p)==9)p++;
    int neg=*address(p)=='-';
    if(neg||*address(p)=='+')p++;
    double v=0,scale=1;
    while((U)(*address(p)-'0')<10)v=v*10+(*address(p++)-'0');
    if(*address(p)=='.'){
      p++;
      while((U)(*address(p)-'0')<10){scale*=0.1;v+=scale*(*address(p++)-'0');}
    }
    if((*address(p)|32)=='e'){
      ++p;
      int down=*address(p)=='-';
      if(down||*address(p)=='+')++p;
      U e=0;
      while(e<310 && (U)(*address(p)-'0')<10)e=e*10+(*address(p++)-'0');
      while(e--)v*=down?0.1:10;
    }
    if(b && !IS("atof"))put(b,p);
    if(IS("__strtof_internal"))v=(float)v;
    top=(top-1)&7;fp[top]=neg?-v:v;
  } else if(IS("atoi")||IS("__strtol_internal")||IS("__strtoul_internal")||IS("__strtoll_internal")){
    U base=IS("atoi")?10:n,p=a;
    while(!boot.error && (*address(p)==' '||(*address(p)>=9&&*address(p)<=13)))p++;
    int neg=*address(p)=='-';
    if(neg || *address(p)=='+')p++;
    if((!base||base==16) && *address(p)=='0' && (*address(p+1)|32)=='x'){p+=2;base=16;}
    if(!base)base=*address(p)=='0'?8:10;
    U start=p;uint64_t value=0;
    for(;!boot.error;p++){
      U c=*address(p),digit=c>='0' && c<='9'?c-'0':(c|32)>='a' && (c|32)<='z'?(c|32)-'a'+10:~0u;
      if(digit>=base)break;
      value=value*base+digit;
    }
    if(neg)value=-value;result=(U)value;
    if(IS("__strtoll_internal"))r[2]=value>>32;
    if(!IS("atoi")&&b)put(b,p==start?a:p);
  } else if(IS("strchr")||IS("index")||IS("strrchr")){
    for(U p=a;!boot.error;p++){
      if(*address(p)==(B)b){result=p;if(!IS("strrchr"))break;}
      if(!*address(p))break;
    }
  } else if (IS("strstr")) {
    for(U i=0;i<1048576&&!boot.error;i++){
      U j=0;
      while(j<65536 && *address(b+j) && *address(a+i+j)==*address(b+j))j++;
      if(!*address(b+j)){result=a+i;break;}
      if(!*address(a+i))break;
    }
  } else if (IS("strcpy") || IS("strlen") || IS("strcmp") || IS("strcoll") || IS("strncmp")) {
    for (U i = 0; i < 1048576 && !boot.error; i++) {
      if (IS("strncmp") && i >= n)
        break;
      if (IS("strcpy")) {
        result = a;
        B v = *address(b + i);
        *address(a + i) = v;
        if (!v)
          break;
      } else if (IS("strlen")) {
        if (!*address(a + i)) {
          result = i;
          break;
        }
      } else {
        result = *address(a + i) - *address(b + i);
        if (result || !*address(a + i))
          break;
      }
    }
  } else if (IS("glutVisibilityFunc"))
    visibility = a;
  else if (IS("glutPassiveMotionFunc") || IS("glutPostRedisplay") ||
           IS("glutSetCursor") || IS("glutIgnoreKeyRepeat")) {
  } else if (IS("pthread_self"))
    result = current + 1;
  else if (IS("pthread_create"))
    return launch(a, n, boot.args[3]);
  else if (IS("pthread_cond_wait") && current) {
    tasks[current].wait = a;
    r[0] = 0;
    ip = pop();
    yieldWorker();
    return 1;
  } else if(gunGame && IS("pthread_cond_wait")){
    // A cooperatively dispatched worker can finish before main starts waiting.
    U i=1;
    while(i<=created && completed[i]!=a)i++;
    if(i<=created){completed[i]=0;mainWait=0;}
    else {
      static U next;
      U tries=0;
      while(tries++<created){
        next=next%created+1;
        if(tasks[next].wake){i=next;break;}
      }
      if(i>created)return 0;
      mainWait=a;
      ip=boot.pc;
      resumeWorker(i);
      return 1;
    }
  } else if (IS("pthread_cond_signal") || IS("pthread_cond_broadcast")) {
    // Only Candy Event::set iterates over waiter-owned list nodes.
    // CRI's audio workers need the ordinary immediate hand-off.
    if(((shooter==LGJ && boot.ret==0x84f8cb4) ||
        (shooter==LGJSP && boot.ret==0x851f018)) && mainWait!=a){
      for(U i=1;i<=created;i++)if(tasks[i].wait==a){
        tasks[i].wait=0;
        tasks[i].wake=boot.frames+1;
        if(IS("pthread_cond_signal"))break;
      }
    }else if(gunGame && current && mainWait==a){
      completed[current]=a;
      if(IS("pthread_cond_broadcast"))for(U i=1;i<=created;i++)
        if(tasks[i].wait==a){tasks[i].wait=0;tasks[i].wake=boot.frames;}
      r[0]=0;ip=pop();
      tasks[current].wake=boot.frames;
      switchTo(0);
      return 1;
    }
    else for (U i = 1; i <= created; i++)
      if (tasks[i].wait == a) {
        tasks[i].wait = 0;
        r[0] = 0;
        ip = pop();
        resumeWorker(i);
        return 1;
      }
    if(gunGame && current)completed[current]=a;
  } else if (IS("pthread_attr_init") || IS("pthread_attr_destroy") ||
             IS("pthread_attr_setstacksize") ||
             IS("pthread_attr_setdetachstate") || IS("pthread_cond_init")) {
  } else if (IS("glXGetVideoSyncSGI"))
    put(a, boot.swaps);
  else if (IS("glXGetRefreshRateSGI"))
    put(a, 60);
  else if (IS("glXWaitVideoSyncSGI"))
    put(n, boot.swaps);
  else if(gunGame && (IS("XextCreateExtension")||IS("XextFindDisplay")||IS("XextAddDisplay"))){
    result=IS("XextCreateExtension")?(ghost?0xaec3900:rambo||shooter?(CAB_SYS+0x3900):0xa7d3900):(ghost?0xaec3940:rambo||shooter?(CAB_SYS+0x3940):0xa7d3940);
    put((ghost?0xaec3944:rambo||shooter?(CAB_SYS+0x3944):0xa7d3944),(ghost?0xaec0000:rambo||shooter?(CAB_SYS+0x0000):0xa7d0000));
  }else if(gunGame && (IS("XMissingExtension")||IS("XextRemoveDisplay"))){
    result=0;
  }
  else if(gunGame && IS("glGetString") && a>=0x1f00 && a<=0x1f03){
    static const char *const strings[]={"NVIDIA Corporation","GeForce 6800","2.0",
      "GL_ARB_multitexture GL_ARB_vertex_buffer_object GL_ARB_vertex_program "
      "GL_ARB_fragment_program GL_EXT_texture_compression_s3tc GL_EXT_framebuffer_object "
      "GL_ARB_shader_objects GL_ARB_vertex_shader GL_ARB_fragment_shader GL_ARB_texture_rectangle"};
    if((shooter==LGJ || shooter==LGJSP || shooter==VT3 || shooter==VF5FS) && a==0x1f03){
      const char extra[]=" GL_ARB_depth_texture GL_ARB_shadow GL_ARB_texture_non_power_of_two"
        " GL_ARB_texture_float GL_ARB_half_float_pixel GL_EXT_packed_depth_stencil"
        " GL_EXT_texture_filter_anisotropic GL_NV_gpu_program_parameters";
      result=(CAB_SYS+0x4c00);
      U j=0;while(strings[3][j]){*address(result+j)=strings[3][j];j++;}
      memcpy(address(result+j),extra,sizeof extra);
    }else{
      result=(ghost?0xaec4000:rambo||shooter?(CAB_SYS+0x4000):0xa7d4000)+(a-0x1f00)*1024;
      const char *src=strings[a-0x1f00];
      for(U i=0;;i++)if(!(*address(result+i)=src[i]))break;
    }
  }
  else if(IS("__cxa_guard_acquire"))result=!*address(a);
  else if(IS("__cxa_guard_release"))*address(a)=1;
  else if(shooter && (IS("__fixunssfdi")||IS("__fixunsdfdi"))){
    double value=IS("__fixunsdfdi")?read64(sp+4):fl(a);
    uint64_t v=!(value>0)?0:value>=0x1p64f?~0ull:(uint64_t)value;
    result=(U)v;r[2]=v>>32;
  }
  else if(IS("__udivdi3")||IS("__umoddi3")||IS("__divdi3")){
    uint64_t x=a|((uint64_t)b<<32), y=n|((uint64_t)boot.args[3]<<32);
    if(!y)return 0;
    uint64_t q=IS("__udivdi3")?x/y:x%y;
    if(IS("__divdi3")){
      if(x==(1ull<<63) && y==~0ull)return 0;
      q=(int64_t)x/(int64_t)y;
    }
    result=q;r[2]=q>>32;
  }else if(gunGame && (IS("glXChooseVisual")||IS("glXGetVisualFromFBConfig"))){
    result=(ghost?0xaec3400:rambo||shooter?(CAB_SYS+0x3400):0xa7d3400);
    put(result,(ghost?0xaec3500:rambo||shooter?(CAB_SYS+0x3500):0xa7d3500));put(result+4,1);put(result+12,24);put(result+16,4);
  }else if(gunGame && IS("XOpenDisplay")){
    result=(ghost?0xaec0000:rambo||shooter?(CAB_SYS+0x0000):0xa7d0000);
    put(result+132,0);put(result+136,1);put(result+140,(ghost?0xaec3800:rambo||shooter?(CAB_SYS+0x3800):0xa7d3800));
    put((ghost?0xaec3808:rambo||shooter?(CAB_SYS+0x3808):0xa7d3808),1);put((ghost?0xaec380c:rambo||shooter?(CAB_SYS+0x380c):0xa7d380c),VIDEO_W);put((ghost?0xaec3810:rambo||shooter?(CAB_SYS+0x3810):0xa7d3810),VIDEO_H);
  }else if(gunGame && IS("XCreateWindow")){
    boot.width=boot.args[4];boot.height=get(sp+24);
    if(!screen && !makeScreen())return 0;
    result=1;
  }else if((rambo||shooter) && IS("XF86VidModeGetAllModeLines")){
    // i386 XF86VidModeModeInfo, 1360x768 at 60 Hz.
    cabinetMode(n,boot.args[3]);
    result=1;
  }else if((rambo||shooter) && (IS("XF86VidModeSwitchToMode")||IS("XF86VidModeSetViewPort"))){
    result=1;
  }else if(gunGame && (IS("XPending")||IS("XGrabPointer"))){
    result=0;
  }else if(gunGame && IS("XTranslateCoordinates")){
    put(get(sp+24),boot.args[3]);put(get(sp+28),boot.args[4]);put(get(sp+32),0);
    result=1;
  }else if(gunGame && (IS("glXCreateContext")||IS("XCreateColormap")||
    IS("XSetStandardProperties")||IS("XMapWindow")||IS("XMoveWindow")||
    IS("XFlush")||IS("XSync")||IS("XWarpPointer")||IS("XSetInputFocus")||IS("XCreateFontCursor")||
    IS("XDefineCursor")||IS("XCreateBitmapFromData")||IS("XCreatePixmapCursor")||
    IS("XFreePixmap")||IS("XAutoRepeatOff"))){
    result=1;
  }
  else if(IS("sysctl")){
    result=~0u; // unavailable in the virtual Linux environment
  }else if(IS("glXQueryExtension") || IS("glXQueryVersion")){
    if(b)put(b,IS("glXQueryVersion")?1:0);
    if(n)put(n,IS("glXQueryVersion")?3:0);
    result=1;
  }else if(IS("glXQueryExtensionsString")){
    const char ext[]="GLX_SGIX_fbconfig GLX_SGIX_pbuffer GLX_ARB_get_proc_address GLX_SGI_video_sync";
    result=(ghost?0xaec3100:rambo||shooter?(CAB_SYS+0x3100):0xa7d3100);memcpy(address(result),ext,sizeof ext);
  }
  else if (IS("XOpenDisplay") || IS("glXGetCurrentDisplay"))
    result = (gunGame?(ghost?0xaec0000:rambo||shooter?(CAB_SYS+0x0000):0xa7d0000):0xa0d0000);
  else if (IS("glXGetCurrentContext") || IS("glXGetCurrentDrawable"))
    result = drawable;
  else if (
           IS("XDefaultScreen") || IS("XRootWindow"))
    result = 1;
  else if (IS("fopen") && pathIs(a, "/proc/bus/pci/00/1f.0"))
    result = PCI;
  else if (IS("fread") && boot.args[3] == PCI && b && n <= 256 / b) {
    for (U i = 0; i < b * n; i++)
      *address(a + i) = pci[i];
    result = n;
  } else if (IS("fclose") && a == PCI) {
  } else if (IS("open") &&
             (pathIs(a, "/dev/input/jj0") || pathIs(a, "/dev/input/jj1") ||
              pathIs(a, "/dev/tts/0") || pathIs(a, "/dev/tts/1")))
    result = ~0u;
  else if (IS("__errno_location")) {
    result = (gunGame?(ghost?0xaec0800:rambo||shooter?(CAB_SYS+0x0800):0xa7d0800):0xa0d0800);
    put(result, 2);
  } else if (IS("open") && pathIs(a, "/dev/lbb"))
    result = LBB;
  else if (IS("open") && pathIs(a, "/dev/i2c/0"))
    result = I2C;
  else if (IS("close") && (a == LBB || a == I2C)) {
  } else if((shooter==VF5FS || shooter==VF5R) && IS("ioctl") && !a && b==0x541b){
    // The cabinet console has no keyboard byte stream. Controls use JVS.
    if(!glSpan(n,4))return 0;
    put(n,0);
  } else if((shooter==VF5FS || shooter==VF5R) && IS("pthread_exit") && current){
    r[0]=a;ip=0xffffffd0;return 1;
  } else if((shooter==VF5FS || shooter==VF5R) && IS("syscall") && a==224){
    result=current+1;
  } else if (IS("ioctl") && a >= 200 && a < 256) {
    // SBXX configures an isolated emulated interface. Store the ifreq values
    // in the savestate; no socket or network setting reaches the host.
    static U nicFlags=0x43,nicIP=0xc820a8c0,nicMask=0x00ffffff,nicBroadcast=0xff20a8c0;
    if((shooter==VF5FS || shooter==VF5R) && b>=0x8913 && b<=0x891c && b!=0x8917 && b!=0x8918){
      if(!glSpan(n,32))return 0;
      U *field=b<=0x8914?&nicFlags:b<=0x8916?&nicIP:b<=0x891a?&nicBroadcast:&nicMask;
      if(!(b&1))*field=b==0x8914?get(n+16)&65535:get(n+20);
      else if(b==0x8913)put(n+16,*field);
      else{put(n+16,2);put(n+20,*field);}
    }else if((shooter==VF5FS || shooter==VF5R) && (b==0x890b || b==0x890c || b==0x891e)){
      result=0;
    }else if (b == 0x8927) {
      *address(n + 16) = 1;
      for (U i = 0; i < 6; i++)
        *address(n + 18 + i) = i + 2;
    } else if (b == 0x8915 || b == 0x891b || b == 0x8919) {
      put(n + 16, 2);
      put(n + 20, b == 0x8915   ? 0xc820a8c0
                  : b == 0x8919 ? 0xff20a8c0
                                : 0x00ffffff);
    } else if (b == 0x8913)
      put(n + 16, 0x43);
    else
      return 0;
  } else if (IS("ioctl")) {
    if (!device(a, b, n))
      return 0;
  } else if (IS("select") && a == LBB + 1) {
    result = !!pending;
    if (!result)
      put(b + 4, 0);
  } else if ((IS("read") || IS("write")) && a == LBB &&
             n <= sizeof shared - cursor) {
    for (U i = 0; i < n; i++, cursor++) {
      if (IS("read"))
        *address(b + i) = shared[cursor];
      else
        shared[cursor] = *address(b + i);
    }
    result = n;
  } else if (IS("glXChooseFBConfig")) {
    put(boot.args[3], 1);
    put((gunGame?(ghost?0xaec0100:rambo||shooter?(CAB_SYS+0x0100):0xa7d0100):0xa0d0100), 1);
    result = (gunGame?(ghost?0xaec0100:rambo||shooter?(CAB_SYS+0x0100):0xa7d0100):0xa0d0100);
  } else if (IS("glXCreatePbuffer")) {
    U width=1024,height=1024;
    for(U i=0;n && i<32;i++){
      U key=get(n+i*8);
      if(!key)break;
      if(key==0x8041)width=get(n+i*8+4);
      if(key==0x8040)height=get(n+i*8+4);
    }
    if(!width||!height||width>4096||height>4096)return 0;
    offWidth=width;offHeight=height;
    boot.pbuffers++;
    result=2;
  } else if (IS("glXMakeCurrent")){
    if(!switchTarget(b))return 0;
    if(b==2)boot.offPasses++;
    result=1;
  } else if (IS("glXCreateNewContext"))result=2;
  else if (IS("XFree"))
    result = 1;
  else if (graphics(name, &result)) {
  } else if (IS("glGenFencesNV") && a < 1024) {
    static U fence;
    for (U i = 0; i < a; i++)
      put(b + i * 4, ++fence);
  } else if (IS("glSetFenceNV") || IS("glFinishFenceNV") ||
             IS("glDeleteFencesNV")) {
  } else if (IS("glIsFenceNV") || IS("glTestFenceNV"))
    result = 1;
  else if (IS("glXDestroyPbuffer") || IS("glXDestroyContext")) {
  } else if (IS("glutExtensionSupported"))
    result = pathIs(a, "GL_ARB_vertex_program") ||
             pathIs(a, "GL_ARB_fragment_program") ||
             pathIs(a, "GL_EXT_framebuffer_object");
  else if (IS("_ZNSs4_Rep10_M_disposeERKSaIcE") ||
           IS("_ZNSs4_Rep10_M_destroyERKSaIcE")) {
    if((shooter==VF5FS && a!=0x8bb24e8) || (shooter==VF5R && a!=0x89a6d68))releaseBlock(a);
  } else if(IS("_ZNSsC1Ev")||IS("_ZNSsaSEPKc")){
    assign(a,b,IS("_ZNSsC1Ev")?0:length(b),0);result=a;
  } else if(PAD_GAME && IS("ldiv")){
    if(!n || (b==0x80000000u && n==~0u))return 0;
    put(a,(int)b/(int)n);put(a+4,(int)b%(int)n);result=a;
  } else if(PAD_GAME && IS("_ZNSsC1EPKcjRKSaIcE")){
    if(n && !glSpan(b,n))return 0;
    assign(a,b,n,0);result=a;
  } else if(PAD_GAME && IS("_ZNSs7replaceEN9__gnu_cxx17__normal_iteratorIPcSsEES2_jc")){
    U src=get(a),size=strsize(a),count=boot.args[3];
    if(size>1048576 || b<src || n<b || n-src>size || count>1048576-size || !glSpan(src,size+1))return 0;
    U len=size-(n-b)+count,p=allocateBlock(len+13);
    if(!p)return 0;
    put(p,len);put(p+4,len);put(p+8,0);
    memcpy(address(p+12),address(src),b-src);
    memset(address(p+12+(b-src)),boot.args[4]&255,count);
    memcpy(address(p+12+(b-src)+count),address(n),size-(n-src)+1);
    put(a,p+12);result=a;
  } else if(PAD_GAME && IS("_ZNSs7replaceEjjPKcj")){
    U size=strsize(a),src=get(a),data=boot.args[3],len=boot.args[4];
    if(b>size || size>1048576 || len>1048576-size || (len && !glSpan(data,len)))return 0;
    if(n>size-b)n=size-b;
    assign(a,src,b,0);
    if(len)assign(a,data,len,1);
    if(size>b+n)assign(a,src+b+n,size-b-n,1);
    result=a;
  } else if((shooter==VF5 || shooter==VF5FS || shooter==VF5R) && (IS("_ZNSsC1EjcRKSaIcE") || IS("_ZNSs12_S_constructEjcRKSaIcE") || IS("_ZNSs6resizeEjc"))){
    int raw=IS("_ZNSs12_S_constructEjcRKSaIcE");
    U size=raw?a:b,keep=IS("_ZNSs6resizeEjc")?strsize(a):0;
    if(size>1048576)return 0;
    if(keep>size)keep=size;
    U p=allocateBlock(size+13);if(!p)return 0;
    put(p,size);put(p+4,size);put(p+8,0);
    if(keep)memcpy(address(p+12),address(get(a)),keep);
    memset(address(p+12+keep),(raw?b:n)&255,size-keep);*address(p+12+size)=0;
    if(!raw)put(a,p+12);
    result=raw?p+12:a;
  } else if((shooter==VF5FS || shooter==VF5R) && IS("_ZNSs6insertEjPKcj")){
    U len=strsize(a),src=get(a),count=boot.args[3];
    if(b>len || len>1048576 || count>1048576-len || (count && !glSpan(n,count)))return 0;
    if(count){
      assign(a,src,b,0);assign(a,n,count,1);
      if(b<len)assign(a,src+b,len-b,1);
    }
    result=a;
  } else if((shooter==VF5 || shooter==VF5FS || shooter==VF5R) && IS("_ZNSs6insertEjRKSsjj")){
    U len=strsize(a),src=get(a),other=strsize(n),from=get(n),pos=boot.args[3],count=boot.args[4];
    if(b>len || pos>other || len>1048576 || other>1048576)return 0;
    if(count>other-pos)count=other-pos;
    if(count>1048576-len)return 0;
    if(count){
      assign(a,src,b,0);assign(a,from+pos,count,1);
      if(b<len)assign(a,src+b,len-b,1);
    }
    result=a;
  } else if(PAD_GAME && IS("_ZNSs5clearEv")){
    assign(a,0,0,0);
  } else if(PAD_GAME && IS("_ZNSs7reserveEj")){
    U size=strsize(a);
    if(b>size){
      if(b>1048576 || heap>BASE+sizeof image-b-32)return 0;
      U base=heap;
      assign(a,get(a),size,0);
      put(base+4,b);heap=base+((b+16)&~3u);
    }
  } else if(IS("_ZNSsD1Ev")){
    put(a,0);
  } else if (IS("_ZNSsC1ERKSs") || (PAD_GAME && IS("_ZNSsC2ERKSs"))) {
    if((shooter==VF5FS || shooter==VF5R) && get(b) && (int)get(get(b)-4)<0)assign(a,get(b),strsize(b),0);
    else{
      U p=get(b);
      if((shooter==VF5FS || shooter==VF5R) && p && p!=(shooter==VF5R?0x89a6d74:0x8bb24f4) && a!=b)put(p-4,get(p-4)+1);
      put(a,p);
    }
    result = a;
  } else if (IS("_ZNSs6assignEPKcj") || IS("_ZNSs6appendEPKcj")) {
    assign(a, b, n, IS("_ZNSs6appendEPKcj"));
    result = a;
  } else if (IS("_ZNSs6appendEjc") && b <= 4096) {
    for (U i = 0; i < b; i++)
      *address((gunGame?(ghost?0xaec2000:rambo||shooter?(CAB_SYS+0x2000):0xa7d2000):0xa0d2000) + i) = n;
    assign(a, (gunGame?(ghost?0xaec2000:rambo||shooter?(CAB_SYS+0x2000):0xa7d2000):0xa0d2000), b, 1);
    result = a;
  } else if (IS("_ZNSs6appendERKSs")) {
    assign(a, get(b), strsize(b), 1);
    result = a;
  } else if (IS("_ZNSsC1ERKSsjj") || IS("_ZNSs6assignERKSsjj") ||
             IS("_ZNSs6appendERKSsjj")) {
    U len = strsize(b), take = boot.args[3];
    if (n > len)
      return 0;
    assign(a, get(b) + n, take > len - n ? len - n : take,
           IS("_ZNSs6appendERKSsjj"));
    result = a;
  } else if (fileIO(name, &result, sp)) {
    if(IS("lseek64") || (shooter==VF5FS && IS("ftello64")))r[2]=result==~0u?~0u:0;
  } else if(gunGame && (IS("__xstat") || (PAD_GAME && IS("__xstat64")))){
    if(boot.missed<48 && (!shooter || !boot.missed || !same(boot.missing[boot.missed-1],boot.path)))
      memcpy(boot.missing[boot.missed++],boot.path,95);
    put((ghost?0xaec0800:rambo||shooter?(CAB_SYS+0x0800):0xa7d0800),2);result=~0u;
  } else if(gunGame && (IS("fopen") || IS("open") || IS("fopen64"))){
    if(boot.missed<48 && (!shooter || !boot.missed || !same(boot.missing[boot.missed-1],boot.path)))
      memcpy(boot.missing[boot.missed++],boot.path,95);
    put((ghost?0xaec0800:rambo||shooter?(CAB_SYS+0x0800):0xa7d0800),2);
    result=IS("open")?~0u:0;
  } else if (IS("fopen") || IS("open") ||
             IS("_ZNSt13basic_filebufIcSt11char_traitsIcEE4openEPKcSt13_Ios_"
                "Openmode")) {
    U p = IS("open") || IS("fopen") ? a : b;
    for (U i = 0; i < 127; i++)
      if (!(boot.path[i] = *address(p + i)))
        break;
    return 0;
  } else if (prefix(name, "_ZNKSs4find") || prefix(name, "_ZNKSs5rfind") ||
             prefix(name, "_ZNKSs13find_first_of") || prefix(name,"_ZNKSs12find_last_of") ||
             prefix(name, "_ZNKSs17find_first_not_of") || prefix(name,"_ZNKSs16find_last_not_of")) {
    U len = strsize(a), p = get(a), num = boot.args[3];
    result = ~0u;
    int rev = prefix(name, "_ZNKSs5rfind") || prefix(name,"_ZNKSs16") || prefix(name,"_ZNKSs12"), single = IS("_ZNKSs16find_last_not_ofEcj") || IS("_ZNKSs4findEcj") || IS("_ZNKSs5rfindEcj"),
        set = prefix(name, "_ZNKSs1");
    if (len > 1048576 || (!single && num > 1048576))
      return 0;
    for (U i = rev ? 0 : n; i < len && (!rev || i <= n); i++) {
      int match = 0;
      if (single)
        match = (*address(p + i) == (B)b) != IS("_ZNKSs16find_last_not_ofEcj");
      else if (set) {
        for (U j = 0; j < num; j++)
          if (*address(p + i) == *address(b + j)) {
            match = 1;
            break;
          }
        if (prefix(name, "_ZNKSs17") || prefix(name,"_ZNKSs16"))
          match = !match;
      } else if (num <= len - i) {
        match = 1;
        for (U j = 0; j < num; j++)
          if (*address(p + i + j) != *address(b + j)) {
            match = 0;
            break;
          }
      }
      if (match) {
        result = i;
        if (!rev)
          break;
      }
    }
  } else if (IS("_ZNSs6assignERKSs")) {
    if((shooter==VF5FS || shooter==VF5R) && get(b) && (int)get(get(b)-4)<0)assign(a,get(b),strsize(b),0);
    else{
      U p=get(b);
      if((shooter==VF5FS || shooter==VF5R) && p && p!=(shooter==VF5R?0x89a6d74:0x8bb24f4) && a!=b)put(p-4,get(p-4)+1);
      put(a,p);
    }
    result = a;
  } else if(shooter==VF5FS && IS("_ZNSbIwSt11char_traitsIwESaIwEE12_M_leak_hardEv")){
    U len=strsize(a),src=get(a);
    if(len>262144 || !glSpan(src,len*4+4))return 0;
    U p=allocateBlock(len*4+16);if(!p)return 0;
    put(p,len);put(p+4,len);put(p+8,~0u);
    memcpy(address(p+12),address(src),len*4+4);put(a,p+12);
  } else if (IS("_ZNSs12_M_leak_hardEv")) {
    // Mutable COW iterators must share one detached buffer for begin()/end().
    assign(a, get(a), strsize(a), 0);
    if(shooter==VF5FS && !boot.error)put(get(a)-4,~0u);
    result = a;
  } else if (shooter==VF5FS && IS("_ZNKSs7compareEjjRKSs")){
    U size=strsize(a),rhs=boot.args[3],len=strsize(rhs);
    if(b>size || size>1048576 || len>1048576)return 0;
    U count=n<size-b?n:size-b,p=get(a)+b,q=get(rhs);
    result=count-len;
    for(U i=0;i<count && i<len;i++){
      U diff=*address(p+i)-*address(q+i);
      if(diff){result=diff;break;}
    }
  } else if (shooter==VF5R && IS("_ZNKSs7compareERKSs")){
    U left=strsize(a),right=strsize(b),p=get(a),q=get(b);
    if((left && !glSpan(p,left)) || (right && !glSpan(q,right)))return 0;
    result=left-right;
    for(U i=0;i<left && i<right;i++){
      U diff=*address(p+i)-*address(q+i);
      if(diff){result=diff;break;}
    }
  } else if (IS("_ZNKSs7compareEPKc")) {
    U p = get(a);
    for (U i = 0; i < 1048576; i++) {
      result = *address(p + i) - *address(b + i);
      if (result || !*address(p + i))
        break;
    }
  } else if((shooter==VF5FS || shooter==VF5R) && IS("modf")){
    union {double d;uint64_t u;} x={read64(sp+4)},whole=x;
    U exponent=(b>>20)&2047;
    if(exponent<1023)whole.u&=1ull<<63;
    else if(exponent<1075)whole.u&=~0ull<<(1075-exponent);
    write64(n,whole.d);
    top=(top-1)&7;
    fp[top]=x.d==whole.d?((b>>31)?-0.0:0.0):x.d-whole.d;
  } else if((shooter==VF5FS || shooter==VF5R) && IS("__isinff")){
    result=(a&0x7fffffff)==0x7f800000?((a>>31)?~0u:1u):0;
  } else if((shooter==VF5FS || shooter==VF5R) && (IS("nextafter") || IS("nextafterf"))){
    top=(top-1)&7;
    if(IS("nextafterf")){
      float x=fl(a),y=fl(b);
      if(x!=x || y!=y)fp[top]=x+y;
      else if(x==y)fp[top]=y;
      else if(!x)fp[top]=fl((b&0x80000000u)|1u);
      else fp[top]=fl(a+((x<y)==(x>0)?1u:~0u));
    }else{
      union {double d;uint64_t u;} x={read64(sp+4)},y={read64(sp+12)};
      if(x.d!=x.d || y.d!=y.d)x.d+=y.d;
      else if(x.d==y.d)x=y;
      else if(!x.d)x.u=(y.u&(1ull<<63))|1;
      else x.u+=(x.d<y.d)==(x.d>0)?1ull:~0ull;
      fp[top]=x.d;
    }
  } else if((shooter==VF5FS || shooter==VF5R) && IS("isinf")){
    result=(!a && (b&0x7fffffff)==0x7ff00000)?((b>>31)?~0u:1u):0;
  } else if((shooter==VF5FS || shooter==VF5R) && IS("sincosf")){
    put(b,bits(sine(fl(a))));put(n,bits(sine(fl(a)+1.5707963267948966)));
  } else if(IS("modff")){
    U exponent=(a>>23)&255;
    U integer=exponent<127?(a&0x80000000):exponent>=150?a:a&(~0u<<(150-exponent));
    put(b,integer);top=(top-1)&7;fp[top]=fl(a)-fl(integer);
  } else if(IS("asinf")||IS("acosf")||IS("acos")||IS("asin")){
    double x=IS("asinf")||IS("acosf")?fl(a):read64(sp+4),y=__builtin_sqrt(1-x*x);
    top=(top-1)&7;fp[top]=prefix(name,"asin")?angle(x,y):angle(y,x);
  } else if((shooter==VF5 || shooter==VF5FS || shooter==VF5R) && IS("roundf")){
    // IEEE binary32, halfway cases round away from zero.
    U mag=a&0x7fffffff,exp=mag>>23;
    if(exp<126)mag=0;
    else if(exp==126)mag=0x3f800000;
    else if(exp<150){
      U unit=1u<<(150-exp);
      mag=(mag+(unit>>1))&~(unit-1);
    }
    top=(top-1)&7;fp[top]=fl((a&0x80000000)|mag);
  } else if(shooter==VF5R && IS("fabsf")){
    top=(top-1)&7;fp[top]=fl(a&0x7fffffff);
  } else if(shooter==VF5R && (IS("htonl") || IS("ntohl")))result=__builtin_bswap32(a);
  else if(shooter==VF5R && IS("ntohs"))result=__builtin_bswap16(a);
  else if(shooter==VF5R && IS("strnlen")){
    result=0;while(result<b && !boot.error && *address(a+result))result++;
  } else if(IS("sqrtf")||IS("sqrt")){
    top=(top-1)&7;
    fp[top]=IS("sqrtf")?__builtin_sqrtf(fl(a)):__builtin_sqrt(read64(sp+4));
  } else if(IS("__isnanf")){
    result=(a&0x7fffffffu)>0x7f800000u;
  } else if(IS("ldexpf")){
    int e=(int)b;
    if(e>300)e=300;
    if(e< -300)e=-300;
    union {uint64_t u;double f;} factor={(uint64_t)(1023+e)<<52};
    top=(top-1)&7;fp[top]=(float)(fl(a)*factor.f);
  } else if(IS("frexp")){
    union {double f;uint64_t u;} v={read64(sp+4)};
    int e=(v.u>>52)&2047,shift=0;
    if(!e && v.f!=0){v.f*=0x1p54;shift=54;e=(v.u>>52)&2047;}
    if(e && e!=2047){
      v.u=(v.u&0x800fffffffffffffull)|(1022ull<<52);
      put(n,e-1022-shift);
    }else put(n,0);
    top=(top-1)&7;fp[top]=v.f;
  } else if(IS("fmod")||IS("fmodf")){
    double x=IS("fmod")?read64(sp+4):fl(a),y=IS("fmod")?read64(sp+12):fl(b);
    double r=__builtin_fabs(x),d=__builtin_fabs(y);
    if(!d || !__builtin_isfinite(r))r=__builtin_nan("");
    else if(r>=d){
      while(d<=r*0.5)d*=2;
      while(r>=__builtin_fabs(y) && d>0){if(r>=d)r-=d;d*=0.5;}
    }
    top=(top-1)&7;fp[top]=__builtin_copysign(r,x);
  } else if(IS("atan")||IS("atan2")||IS("atanf")||IS("atan2f")){
    int single=IS("atanf")||IS("atan2f");
    double y=single?fl(a):read64(sp+4);
    double x=prefix(name,"atan2")?(single?fl(b):read64(sp+12)):1;
    top=(top-1)&7;fp[top]=angle(y,x);
  } else if (IS("log") || IS("logf") || IS("log10") || IS("exp") || IS("expf") || IS("log10f") || IS("pow") ||
             IS("powf") || IS("cos") || IS("sin") || IS("sinf") || IS("cosf") ||
             IS("tan") || IS("tanf")) {
    int single =
        IS("logf") || IS("expf") || IS("log10f") || IS("powf") || IS("cosf") || IS("sinf") || IS("tanf");
    double x = single ? fl(a) : read64(sp + 4),
           y = single ? fl(b) : read64(sp + 12);
    top = (top - 1) & 7;
    fp[top] = prefix(name, "log")
                  ? logarithm(x) / (prefix(name,"log10") ? 2.302585092994046 : 1)
              : prefix(name, "pow")
                  ? (x == 0 ? 0 : exponential(y * logarithm(x)))
              : prefix(name,"exp")  ? exponential(x)
              : prefix(name, "cos") ? sine(x + 1.5707963267948966)
              : prefix(name, "tan") ? sine(x) / sine(x + 1.5707963267948966)
                                    : sine(x);
  } else if((rambo||ghost||shooter) && IS("sscanf")){
    // Particle headers contain literal labels, words and decimal fields.
    U src=a,fmt=b;
    while(!boot.error && *address(fmt) && fmt-b<2048 && result<16){
      B c=*address(fmt++);
      if(c<=32){while(*address(src) && *address(src)<=32)src++;continue;}
      if(c!='%'){if(*address(src++)!=c)break;continue;}
      while(*address(src) && *address(src)<=32)src++;
      if(!*address(src)){if(!result)result=~0u;break;}
      U dst=get(sp+12+result*4),start=src;
      c=*address(fmt++);
      U width=0,isLong=0;
      if(PAD_GAME && *address(fmt-1)!='0'){
        while(c>='0' && c<='9'){width=width*10+c-'0';c=*address(fmt++);}
        if(c=='l'){isLong=1;c=*address(fmt++);}
      }
      if(!width || width>1048576)width=1048576;
      if((shooter==VF5 || shooter==VF5FS || shooter==VF5R || shooter==VT3) && (c=='f'||c=='e'||c=='g')){
        int neg=*address(src)=='-';
        if(neg || *address(src)=='+')src++;
        U digits=0,dot=0;double v=0,scale=1;
        while(src-start<width){
          U digit=*address(src);
          if(!dot && digit=='.'){dot=1;src++;continue;}
          if(digit-'0'>9)break;
          if(dot){scale*=0.1;v+=scale*(digit-'0');}
          else v=v*10+(digit-'0');
          digits++;src++;
        }
        if(!digits)break;
        if(src-start<width && (*address(src)|32)=='e'){
          U q=src+1,e=0;
          int down=*address(q)=='-';
          if(down || *address(q)=='+')q++;
          if(q-start<width && (U)(*address(q)-'0')<10){
            src=q;
            while(src-start<width && (U)(*address(src)-'0')<10){
              if(e<400)e=e*10+*address(src)-'0';
              src++;
            }
            while(e--)v*=down?0.1:10;
          }
        }
        if(neg)v=-v;
        if(isLong)write64(dst,v);else put(dst,bits((float)v));
      }else if(c=='s'){
        while(*address(src)>32 && src-start<width && src-start<1048576)src++;
        if(!glSpan(dst,src-start+1)||!glSpan(start,src-start))return 0;
        memcpy(address(dst),address(start),src-start);*address(dst+src-start)=0;
      }else if((shooter==OR2 || shooter==VT3) && c=='0' && *address(fmt)=='8' && (*address(fmt+1)|32)=='x'){
        fmt+=2;
        U v=0;
        while(src-start<8){
          U d=*address(src);
          if(d>='0' && d<='9')d-='0';
          else if((d|32)>='a' && (d|32)<='f')d=(d|32)-'a'+10;
          else break;
          v=v*16+d;src++;
        }
        if(src==start)break;
        put(dst,v);
      }else if(c=='d'||c=='u'){
        int neg=*address(src)=='-';
        if(neg||*address(src)=='+')src++;
        if((U)(*address(src)-48)>=10)break;
        U v=0;
        while(src-start<width && (U)(*address(src)-48)<10)v=v*10+*address(src++)-48;
        put(dst,neg?0-v:v);
      }else return 0;
      result++;
    }
  } else if(shooter==OR2 && IS("snprintf") && !n){
    if(b && glSpan(a,1))*address(a)=0;
    result=~0u;
  } else if (IS("snprintf") || IS("vsnprintf"))
    result = format(a, b, n, IS("snprintf") ? sp + 16 : boot.args[3]);
  else if (IS("sprintf") || IS("vsprintf"))
    result = format(a, 1048576, b, IS("sprintf") ? sp + 12 : n);
  else if (IS("printf") || IS("fprintf") || IS("puts") || IS("fflush")) {
    if(gunGame && !IS("fflush")){
      char *line=boot.log[boot.logCount++%48];U src=IS("fprintf")?b:a;
      for(U i=0;i<95;i++)if(!(line[i]=*address(src+i)))break;
    }
  } else if (IS("strncat")) {
    U end = a + length(a), i = 0;
    while (i < n && i < 1048576 && !boot.error) {
      B ch = *address(b + i);
      if (!ch) break;
      *address(end + i) = ch;
      i++;
    }
    if (i == 1048576 && i < n) boot.error = 1;
    if (!boot.error) *address(end + i) = 0;
    result = a;
  } else if (IS("strcat")) {
    U end = a + length(a);
    for (U i = 0; i < 65536 && !boot.error; i++)
      if (!(*address(end + i) = *address(b + i)))
        break;
    result = a;
  } else if (IS("glutEntryFunc") || IS("pthread_detach") ||
             IS("pthread_setschedparam") || IS("pthread_attr_setschedparam") ||
             IS("pthread_attr_setschedpolicy") ||
             IS("pthread_cond_broadcast") || IS("pthread_cond_signal") ||
             IS("sem_destroy")) {
  } else if (IS("pthread_getschedparam")) {
    put(b, 0);
    put(n, 0);
  } else if (IS("time")) {
    result = 1167609600 + boot.frames / 60;
    if (a)
      put(a, result);
  } else if(shooter==VF5FS && (IS("random") || IS("rand") || IS("srand"))){
    // Linux default 31-word additive generator. Keep all state in the savestate.
    static U state[31],rear,ready;
    if(!ready || IS("srand")){
      state[0]=IS("srand") && a?a:1;
      for(U i=1;i<31;i++){
        int64_t v=(int64_t)(int32_t)state[i-1]*16807%2147483647;
        state[i]=(U)(v<0?v+2147483647:v);
      }
      for(U i=0;i<310;i++)state[(i+3)%31]+=state[i%31];
      rear=0;ready=1;
    }
    if(!IS("srand")){
      U front=(rear+3)%31;
      state[front]+=state[rear];result=state[front]>>1;rear=(rear+1)%31;
    }
  } else if (IS("srand")) {
  } else if (IS("rand")) {
    static U seed = 1;
    seed = seed * 1103515245 + 12345;
    result = seed >> 1;
  } else if (IS("glutGet"))
    result = a == 102   ? VIDEO_W
             : a == 103 ? VIDEO_H
             : a == 700 ? boot.frames * 1000 / 60
                        : 0;
  else if (prefix(name,"SEGAAPI_")&&sound(name,&result)){}
  else if (IS("SEGAAPI_Init") || prefix(name, "SEGAAPI_Set") ||
           IS("SEGAAPI_Reset") || IS("SEGAAPI_Stop") || IS("SEGAAPI_Play") ||
           IS("SEGAAPI_Pause") || IS("SEGAAPI_UpdateBuffer")) {
  } else if (IS("pthread_once")) {
    if (!get(a)) {
      put(a, 1);
      ip = b;
      return 1;
    }
  } else if (IS("pthread_cond_destroy") || IS("pthread_join")) {
  } else if (PAD_GAME && IS("glutMainLoop") && !boot.display && boot.idle){
    push(0xffffffb4);ip=boot.idle;return 1;
  } else if (IS("glutMainLoop") && boot.display) {
    if (visibility) {
      push(1);
      push(0xffffffb0);
      ip = visibility;
    } else {
      push(0xffffffc0);
      ip = boot.display;
    }
    return 1;
  } else if ((IS("glutSwapBuffers")||IS("glXSwapBuffers")) && gpu) {
    struct {
      U x, y, w, h, format, type;
      U *ptr;
    } read = {0, 0, SURFACE_W, VIDEO_H, 0x80e1, 0x1401, raw};
    gpu(217, (uint64_t)&read, 0, 0, 0, 0);
    U origin=0;
    if(SURFACE_W>VIDEO_W){
      // Preserve both halves for LoadState. Show the other projector when
      // the first is blank, including during the start-up diagnostics.
      U variation[2]={0,0};
      for(U side=0;side<2;side++){
        U base=side*VIDEO_W;
        for(U y=0;y<VIDEO_H && !variation[side];y++)
          for(U x=0;x<VIDEO_W;x++)
            if((raw[base+y*SURFACE_W+x]^raw[base])&0xffffff){variation[side]=1;break;}
      }
      if(!variation[0] && variation[1])origin=VIDEO_W;
    }
    for (U y = 0; y < VIDEO_H; y++)
      for (U x = 0; x < VIDEO_W; x++)
        pixels[y * VIDEO_W + x] = raw[(VIDEO_H-1 - y) * SURFACE_W + origin + x] | 0xff000000;
    if(IS("glXSwapBuffers") || (shooter==OR2 && !boot.display))yielded=2;
    if(shooter==OR2)drawGlyphs();
    boot.swaps++;
    if(ghost)ghostSwapped=1;
    boot.changed = 0;
    for (U i = 0; i < VIDEO_W * VIDEO_H; i++)
      if (pixels[i] != pixels[0])
        boot.changed++;
    if (boot.changed && !boot.visible)
      boot.visible = boot.frames;
  } else if (IS("gluPerspective") && gpu) {
    double half=read64(sp+4)*0.008726646259971648,ratio=read64(sp+12);
    double z=read64(sp+20),far=read64(sp+28);
    double topY=z*sine(half)/sine(1.5707963267948966-half);
    double args[]={-topY*ratio,topY*ratio,-topY,topY,z,far};
    checkedGL(918,(uint64_t)args,0,0,0,0);
  } else if (IS("gluOrtho2D") && gpu) {
    double args[] = {read64(sp + 4),
                     read64(sp + 12),
                     read64(sp + 20),
                     read64(sp + 28),
                     -1,
                     1};
    gpu(988, (uint64_t)args, 0, 0, 0, 0);
  } else if (IS("gluLookAt") && gpu) {
    double eye[3], front[3], up[3], side[3];
    float mat[16] = {0};
    mat[15] = 1;
    for (int i = 0; i < 3; i++) {
      eye[i] = read64(sp + 4 + 8 * i);
      front[i] = read64(sp + 28 + 8 * i) - eye[i];
      up[i] = read64(sp + 52 + 8 * i);
    }
    for (int i = 0; i < 3; i++) {
      int j = (i + 1) % 3, k = (i + 2) % 3;
      side[i] = front[j] * up[k] - front[k] * up[j];
    }
    for (int k = 0; k < 2; k++) {
      double *v = k ? side : front;
      double mag = __builtin_sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
      if (mag)
        for (int i = 0; i < 3; i++)
          v[i] /= mag;
    }
    for (int i = 0; i < 3; i++) {
      int j = (i + 1) % 3, k = (i + 2) % 3;
      mat[i * 4] = side[i];
      mat[4 * i + 1] = side[j] * front[k] - side[k] * front[j];
      mat[i * 4 + 2] = -front[i];
      eye[i] = -eye[i];
    }
    float *ptr = mat;
    gpu(976, (uint64_t)&ptr, 0, 0, 0, 0);
    gpu(1084, (uint64_t)eye, 0, 0, 0, 0);
  } else if (IS("glutGetModifiers"))
    result = 0;
  else if (IS("inet_addr")) {
    U part = 0, shift = 0;
    for (U i = 0; i < 16; i++) {
      B v = *address(a + i);
      if (v == '.' || !v) {
        result |= part << shift;
        shift += 8;
        part = 0;
        if (!v || shift >= 32)
          break;
      } else
        part = part * 10 + v - '0';
    }
  } else if(shooter==VF5 && IS("__h_errno_location")){
    result=CAB_SYS+0x810;
  } else if(shooter==VF5 && (IS("gethostbyname") || IS("gethostbyname_r"))){
    // Cabinet is disconnected. Do not consult host DNS.
    put(CAB_SYS+0x810,1);
    if(IS("gethostbyname_r")){put(boot.args[4],0);put(get(sp+24),1);}
  } else if((shooter==VF5FS || shooter==VF5R) && IS("kill")){
    result=a==121?0:~0u;
    if(result)put(CAB_SYS+0x800,3);
  } else if((shooter==VF5FS || shooter==VF5R) && (IS("waitpid") || IS("execlp") || IS("umount"))){
    result=~0u;put(CAB_SYS+0x800,IS("waitpid")?10:2);
  } else if((shooter==VF5FS || shooter==VF5R) && IS("inet_ntop")){
    U len=boot.args[3],used=0;
    if(a!=2 || !glSpan(b,4) || !glSpan(n,len))return 0;
    B temp[16];
    for(U i=0;i<4;i++){
      U part=*address(b+i);
      if(part>=100)temp[used++]='0'+part/100;
      if(part>=10)temp[used++]='0'+part/10%10;
      temp[used++]='0'+part%10;temp[used++]=i==3?0:'.';
    }
    if(used<=len){memcpy(address(n),temp,used);result=n;}
    else put(CAB_SYS+0x800,28);
  } else if((shooter==VF5FS || shooter==VF5R) && IS("htons")){
    result=((a&255)<<8)|((a>>8)&255);
  } else if((shooter==VF5FS || shooter==VF5R) && IS("inet_pton")){
    U part=0,addr=0,digits=0,shift=0;
    if(a!=2){result=~0u;put(CAB_SYS+0x800,97);}
    else for(U i=0;i<16;i++){
      U ch=*address(b+i);
      if(ch-'0'<10){
        if((digits && !part) || ++digits>3)break;
        part=10*part+ch-'0';if(part>255)break;
      }else if(digits && (!ch || ch=='.')){
        addr|=part<<shift;
        if(!ch){if(shift==24){put(n,addr);result=1;}break;}
        if(shift==24)break;
        shift+=8;part=digits=0;
      }else break;
    }
  } else if((shooter==VF5FS || shooter==VF5R) && a>=200 && a<256 && (IS("listen") || IS("shutdown"))){
    result=0;
  } else if((shooter==VF5FS || shooter==VF5R) && a>=200 && a<256 && IS("accept")){
    result=~0u;put(CAB_SYS+0x800,11);
  } else if((shooter==VF5FS || shooter==VF5R) && (IS("socket") || (IS("close") && a>=200 && a<256))){
    static B sockets[56];
    if(IS("close"))sockets[a-200]=0;
    else{
      U i=0;
      while(i<56 && (sockets[i] || (i>=10 && i<18)))i++;
      if(i==56){result=~0u;put(CAB_SYS+0x800,24);}
      else{sockets[i]=1;result=200+i;}
    }
  } else if (IS("socket")) {
    static U fd = 200;
    result = fd++;
  } else if (a >= 200 && a < 256 &&
             (IS("bind") || IS("setsockopt") || IS("fcntl") || IS("close"))) {
  } else if (a >= 200 && a < 256 && (IS("sendto") || IS("send")))
    result = n;
  else if (a >= 200 && a < 256 &&
           (IS("recvfrom") || IS("recv") || IS("connect"))) {
    result = ~0u;
    put((gunGame?(ghost?0xaec0800:rambo||shooter?(CAB_SYS+0x0800):0xa7d0800):0xa0d0800), 11);
  } else if (IS("select") && a >= 200 && a < 257)
    result = 0;
  else if (IS("inet_ntoa")) {
    result = (gunGame?(ghost?0xaec1000:rambo||shooter?(CAB_SYS+0x1000):0xa7d1000):0xa0d1000);
    U p = result;
    for (U i = 0; i < 4; i++) {
      U part = (a >> (8 * i)) & 255;
      if (part >= 100)
        *address(p++) = '0' + part / 100;
      if (part >= 10)
        *address(p++) = '0' + part / 10 % 10;
      *address(p++) = '0' + part % 10;
      *address(p++) = i == 3 ? 0 : '.';
    }
  } else if (IS("system"))
    result = shooter==VF5 && pathIs(a,"ifconfig eth0 | grep \"Mask\" > /dev/null")?0:~0u;
  else if (IS("getenv"))
    result = 0;
  else if ((IS("read") || IS("write") || IS("close") || IS("tcflush")) &&
           a == ~0u) {
    put((gunGame?(ghost?0xaec0800:rambo||shooter?(CAB_SYS+0x0800):0xa7d0800):0xa0d0800), 9);
    result = ~0u;
  } else if (IS("qsort"))
    return sortStart(a, b, n, boot.args[3]);
  else if (IS("isprint"))
    result = a >= 32 && a <= 126;
  else if (IS("isspace"))
    result = a == 32 || (a >= 9 && a <= 13);
  else if ((shooter==VF5FS || shooter==VF5R) && (IS("isalnum") || IS("iswalnum") || IS("isalpha")))
    result = ((a|32)-97u<26) || (!IS("isalpha") && a-48u<10);
  else if (IS("isdigit"))
    result = a >= 48 && a <= 57;
  else if (IS("isxdigit"))
    result = (a >= 48 && a <= 57) || ((a | 32) >= 97 && (a | 32) <= 102);
  else if (IS("tolower"))
    result = a >= 65 && a <= 90 ? a + 32 : a;
  else if (IS("toupper"))
    result = a >= 97 && a <= 122 ? a - 32 : a;
  else if (IS("gluErrorString")) {
    const char *msg = a == 0x500   ? "invalid enumerant"
                      : a == 0x501 ? "invalid value"
                      : a == 0x502 ? "invalid operation"
                                   : "OpenGL error";
    result = (gunGame?(ghost?0xaec1200:rambo||shooter?(CAB_SYS+0x1200):0xa7d1200):0xa0d1200);
    for (U i = 0;; i++)
      if (!(*address(result + i) = msg[i]))
        break;
  } else
    return 0;
  r[0] = result;
  ip = pop();
  if((shooter==VF5 || shooter==VF5R) && (IS("mallinfo") || IS("_ZNKSt15basic_stringbufIcSt11char_traitsIcESaIcEE3strEv")))sp+=4;
  if(PAD_GAME && (IS("ldiv") || IS("_ZNSi5tellgEv") || ((shooter==VF5FS || shooter==VF5R) && IS("_ZNKSt19basic_ostringstreamIcSt11char_traitsIcESaIcEE3strEv"))))sp+=4;
  return 1;
}
