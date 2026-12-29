// Save only the central directory index and read position per guest handle.
typedef struct { U id,size,pos,adx; } File;
enum { FILE_COUNT=96 };
static File handles[FILE_COUNT];
static int glSpan(U ptr,U n);
static int prefix(const char *,const char *);
static U length(U);
static void releaseBlock(U);
static U allocateBlock(U);
// Cabinet flags are ephemeral guest files. Never invoke a host shell.
static U rideInitialized,mediaLogo,seatInitialized;
static int fileIO(const char *name, U *result, U guestSp) {
  U a = boot.args[0], b = boot.args[1], n = boot.args[2],
    handle = (same(name, "fread") || same(name,"fwrite")) ? boot.args[3] : a;
  // Cabinet diagnostics are virtual files. No shell or host device access.
  static const char *const reports[]={"1048576\n","NVIDIA\n","Creative\n"};
  static U report,offset;
  // Emulated cabinet network only. The address matches SIOCGIFADDR.
  static const char *const network[]={
    "121 dhcpcd-bin eth0\n","121\n",
    "default 192.168.32.1 0.0.0.0 UG 0 0 0 eth0\n",
    "eth0      Link encap:Ethernet\n          inet addr:192.168.32.200  Bcast:192.168.32.255  Mask:255.255.255.0\n",
    "121\n","nameserver 192.168.32.1\n",
    "192.168.32.200\n","255.255.255.0\n","192.168.32.1\n",""
  };
  if((shooter==VF5 || shooter==VF5FS || shooter==VF5R) && same(name,"popen")){
    // Return the output of the cabinet's fixed queries as plain data.
    const char *fields[]={
      "ifconfig eth0 | grep \"inet addr\" | awk '{print $2;}'| sed s#addr:##",
      "ifconfig eth0 | grep \"Mask\" | awk '{print $4;}'| sed s#Mask:##",
      "grep nameserver /etc/resolv.conf | awk 'NR==1{print $2;}'",
      "grep nameserver /etc/resolv.conf | awk 'NR==2{print $2;}'"
    };
    for(U i=0;i<4;i++)if(pathIs(a,fields[i])){
      report=9+i;offset=0;*result=197;return 1;
    }
    const char *cmd[]={"pgrep -fl eth0","pgrep dhcpcd-bin","route","ifconfig eth0","busybox ps"};
    for(U i=0;i<5;i++)if(pathIs(a,cmd[i])){
      report=3+(i==4?0:i);offset=0;*result=197;return 1;
    }
  }
  if((shooter==VF5 || shooter==VF5FS || shooter==VF5R) && same(name,"fgets") && n==197){
    const char *s=report<3?reports[report]:network[report-3];
    if(!b || !s[offset]){*result=0;return 1;}
    U i=0;
    while(i<b-1 && s[offset]){
      B c=s[offset++];*address(a+i++)=c;if(c==10)break;
    }
    *address(a+i)=0;*result=a;return 1;
  }
  if(gunGame && same(name,"popen")){
    offset=0;
    report=pathIs(a,"cat /proc/meminfo |grep MemTotal| awk '{print $2;}'")?0:
           *address(a)=='c'?1:2;
    *result=197;return 1;
  }
  if(gunGame && same(name,"pclose") && a==197){*result=0;return 1;}
  if(gunGame && same(name,"fread") && handle==197 && b){
    const char *s=report<3?reports[report]:network[report-3];
    U i=0;
    while(i/b<n && s[offset])*address(a+i++)=s[offset++];
    *result=i/b;return 1;
  }
  static const char *const proc[]={"2.6.10_mvl40\n","78165360\n","ST3400832A\n"};
  static const char *const procPath[]={"/proc/sys/kernel/osrelease","/proc/ide/hdb/capacity","/proc/ide/hdb/model"};
  static int warning;
  // SBQU enumerates files in the mounted game directory with glob64.
  // A star is restricted to one path component and never reaches the host.
  if(shooter==VF5R && same(name,"globfree64")){
    if(!glSpan(a,8))return 0;
    releaseBlock(get(a+4));put(a,0);put(a+4,0);return 1;
  }
  if(shooter==VF5R && same(name,"glob64")){
    U out=boot.args[3],len=length(a);
    if(b || n || len>=128 || !glSpan(out,16))return 0;
    const char *pat=(const char*)address(a),*base=pat;
    if(prefix(pat,"/home/disk0/"))base+=12;
    else if(prefix(pat,"./"))base+=2;
    U count=0,bytes=0,vec=0,offset=0;
    memset(address(out),0,16);
    for(U pass=0;pass<2;pass++){
      for(U i=0;i<entryCount;i++){
        const char *src=entries[i].path,*p=base,*q=src,*star=0,*retry=0;
        while(*q){
          if(*p=='*'){star=++p;retry=q;}
          else if(*p==*q || (*p=='?' && *q!='/')){p++;q++;}
          else if(star && *retry && *retry!='/'){q=++retry;p=star;}
          else break;
        }
        while(*p=='*')p++;
        if(*q || *p)continue;
        U size=(base-pat)+(q-src)+1;
        if(!pass)bytes+=size;
        else{
          put(vec+4*count,offset);
          memcpy(address(offset),pat,base-pat);
          memcpy(address(offset+(base-pat)),src,q-src+1);offset+=size;
        }
        count++;
      }
      if(!count){*result=3;return 1;}
      if(!pass){
        vec=allocateBlock(bytes+4*(count+1));if(!vec)return 0;
        offset=vec+4*(count+1);count=0;
      }
    }
    put(vec+4*count,0);put(out,count);put(out+4,vec);*result=0;return 1;
  }
  // Directory cursors traverse only the original mounted ZIP.
  static struct {char prefix[128];U pos,len;} dirs[8];
  int dir=(rambo||shooter) && same(name,"opendir");
  int wideDir=(shooter==VF5FS || shooter==VF5R) && same(name,"readdir64_r");
  if((rambo||shooter) && (same(name,"readdir")||same(name,"closedir")||wideDir||
      ((shooter==VF5FS || shooter==VF5R) && same(name,"rewinddir")))){
    U k=a-210;
    if(k>=8 || !dirs[k].len)return 0;
    if(same(name,"closedir")){dirs[k].len=0;return 1;}
    if(same(name,"rewinddir")){dirs[k].pos=0;return 1;}
    if(wideDir){
      if(!glSpan(n,4))return 0;
      put(n,0);*result=0;
    }
    while(dirs[k].pos<entryCount){
      U idx=dirs[k].pos++,j=0;
      const char *p=entries[idx].path;
      while(j<dirs[k].len && p[j]==dirs[k].prefix[j])j++;
      if(j!=dirs[k].len || !p[j])continue;
      p+=j;j=0;
      while(p[j] && p[j]!='/')j++;
      if(p[j])continue;
      if(wideDir){
        U size=(j+27)&~7u;
        if(!glSpan(b,size))return 0;
        put(b,idx+1);put(b+4,0);put(b+8,idx+1);put(b+12,0);
        put(b+16,size|(8u<<16));memcpy(address(b+19),p,j+1);put(n,b);break;
      }
      U d=(CAB_SYS+0x7000)+k*288;
      put(d,idx+1);put(d+4,idx+1);put(d+8,((j+15)&~3u)|(8<<16));
      memcpy(address(d+11),p,j+1);*result=d;break;
    }
    return 1;
  }
  if((rambo||shooter) && same(name,"fnmatch")){
    U pat=a,s=b,star=0,retry=0;
    for(U steps=0;steps<4096;steps++){
      B c=*address(pat),v=*address(s);
      if(c=='*'){star=++pat;retry=s;continue;}
      if(!v){*result=!!c;return 1;}
      if(c==v||c=='?'){pat++;s++;continue;}
      if(!star){*result=1;return 1;}
      s=++retry;pat=star;
    }
    return 0;
  }
  int stat=gunGame && (same(name,"__xstat") || same(name,"__lxstat") || (PAD_GAME && (same(name,"__xstat64") || ((shooter==VF5FS || shooter==VF5R) && same(name,"__lxstat64")))));
  if(dir || stat || same(name, "fopen") || same(name,"fopen64") || same(name, "open")) {
    if(stat)a=b;
    for (U i = 0; i < 127; i++)
      if (!(boot.path[i] = *address(a + i)))
        break;
    const char *path = boot.path;
    if (path[0] == '.' && path[1] == '/') path += 2;
    if(!PAD_GAME && gunGame && path[0]=='.' && path[1]=='.' && path[2]=='/')path+=3;
    char rooted[160];
    if(PAD_GAME){
      const char *base=shooter==OR2?(testBoot?"or2g/disk0/JenTest/":"or2g/disk0/Jennifer/"):
                       shooter==VT3?"vt3_Lindbergh/":"";
      const char *mount="/home/disk0/";
      U j=0;
      while(mount[j] && path[j]==mount[j])j++;
      if(!mount[j]){path+=j;base=shooter==OR2?"or2g/disk0/":"";}
      if(*base && *path!='/'){
        U len=0;
        while(*base)rooted[len++]=*base++;
        while(*path && len<159)rooted[len++]=*path++;
        rooted[len]=0;path=rooted;
      }
    }
    char normalized[128];
    if(PAD_GAME || rambo || shooter==LGJ || shooter==LGJSP || shooter==HOTD4SP){
      U j=0;
      for(U i=0;i<127 && path[i];i++){
        if(j && normalized[j-1]=='/'){
          if(path[i]=='/')continue;
          if(path[i]=='.' && path[i+1]=='.' && path[i+2]=='/'){
            j--;
            while(j && normalized[j-1]!='/')j--;
            i+=2;continue;
          }
          if(path[i]=='.' && path[i+1]=='/'){i++;continue;}
        }
        normalized[j++]=path[i];
      }
      normalized[j]=0;path=normalized;
    }
    if(shooter && shooter!=HOTDEX){
      const char root[]="/home/disk0/";
      U i=0;
      while(root[i] && root[i]==path[i])i++;
      if(!root[i])path+=i;
    }
    if(dir){
      U k=0,j=0;
      while(k<8 && dirs[k].len)k++;
      if(k==8)return 0;
      while(j<126 && path[j]){dirs[k].prefix[j]=path[j];j++;}
      if(!j)return 1;
      if(path[j-1]!='/')dirs[k].prefix[j++]='/';
      dirs[k].prefix[j]=0;dirs[k].len=j;dirs[k].pos=0;
      *result=210+k;return 1;
    }
    if((shooter==LGJ || shooter==LGJSP) && path[0]=='/'){
      const char *roots[]={"/usr/lib/boot/","/shader/","/extraShader/","/data/"};
      for(U j=0;j<4;j++){
        U i=0;
        while(roots[j][i] && roots[j][i]==path[i])i++;
        if(!roots[j][i]){path+=j?1:i;break;}
      }
    }
    U id=lookupEntry(path);
    if(!id && shooter==OR2 && !testBoot){
      const char *leaf=boot.path;
      U j=0;
      while(j<8 && ((leaf[j]>='0' && leaf[j]<='9') || (leaf[j]>='a' && leaf[j]<='f')))j++;
      if(j==8 && same(leaf+j,".fp")){
        char shader[64]="or2g/disk0/Jennifer/shader/fs/psd/";
        U start=0;while(shader[start])start++;
        memcpy(shader+start,leaf,12);id=lookupEntry(shader);
      }
    }
    if(gunGame && !id){
      const char *root="/usr/lib/boot/";
      U i=0;
      while(root[i] && root[i]==path[i])i++;
      if(!root[i])path+=i;
      char local[136]="elf/";
      if(ghost)memcpy(local,"vsg_l/",6);
      for(i=0;i<127 && path[i];i++)local[(ghost?6:4)+i]=path[i];
      id=lookupEntry(local);
    }
    U len=0;
    if((shooter==VF5 || shooter==VF5FS || shooter==VF5R) && (same(path,"/var/run/dhcpcd-eth0.pid") || same(path,"/etc/resolv.conf"))){
      U idx=same(path,"/etc/resolv.conf")?5:4;
      id=MAX_ENTRIES+6+idx;while(network[idx][len])len++;
    }
    if(gunGame)for(U k=0;k<3;k++)if(same(path,procPath[k])){
      id=MAX_ENTRIES+1+k;
      while(proc[k][len])len++;
    }
    if((shooter==LGJ || shooter==LGJSP || shooter==VT3 || shooter==VF5FS) && same(path,"/proc/bus/pci/01/00.0")){
      id=MAX_ENTRIES+5;len=sizeof pciCard;
    }
    if(gunGame && same(path,"/var/tmp/warning")){
      if(!stat && (same(name,"open")?(b&64):*address(b)=='w'))warning=1;
      if(warning)id=MAX_ENTRIES+4;
    }
    if(shooter==LGJSP && same(path,"/var/tmp/seatini")){
      if(!stat && (same(name,"open")?(b&64):*address(b)=='w'))seatInitialized=1;
      if(seatInitialized)id=MAX_ENTRIES+4;
    }
    if(shooter && ((rideInitialized && same(path,"/var/tmp/atr_init")) ||
                   (mediaLogo && same(path,"/var/tmp/mwlogo"))))id=MAX_ENTRIES+4;
    if(!id)return 0;
    if(id<=MAX_ENTRIES)len=entries[id-1].size;
    if(stat){
      for(U i=0;i<((same(name,"__xstat64") || ((shooter==VF5FS || shooter==VF5R) && same(name,"__lxstat64")))?96u:88u);i+=4)put(n+i,0);
      put(n+16,0100644);put(n+20,1);put(n+44,len);
      *result=0;return 1;
    }
    for (U j=0;j<(gunGame?FILE_COUNT:16);j++) {
      File *f=&handles[j];
      if(f->id)continue;
      f->id=id;
      f->size=len;
      f->pos=0;
      f->adx=1;
      for(U k=0;k<8;k++)if(path[k]!="rom/adx/"[k]){f->adx=0;break;}
      if(gunGame && same(path,"fs/bgm/voice.afs"))f->adx=2;
      if(gunGame && same(path,"fs/bgm/bgm.afs"))f->adx=3;
      if(f->adx && !gunGame){
        boot.adxOpens++;
        if(path[8]=='v'&&path[9]=='o')f->adx=2;
        else if(f->size>512*1024)f->adx=3;
      }
      if (*path=='s') boot.shaders++;
      *result=100+j;
      return 1;
    }
    return 0;
  }
  if((rambo||ghost||shooter) && same(name,"fgets"))handle=n;
  if(handle<100 || handle>=100+FILE_COUNT || !handles[handle-100].id)return 0;
  U j=handle-100, pos=handles[j].pos;
  File *f=&handles[j];
  if(same(name,"fclose") || same(name,"close"))
    f->id=0;
  else if ((shooter==LGJ || shooter==LGJSP) && same(name,"fwrite") && f->id<=MAX_ENTRIES){
    // A compiled shader cache write is redundant only if it matches the ZIP.
    const Entry *e=entries+f->id-1;
    if(!pos && n==1 && b==e->size && glSpan(a,b) && crc32(address(a),b)==e->crc){
      f->pos=b;
      *result=1;
    }else *result=0;
  }
  else if (f->id==MAX_ENTRIES+4 && (same(name,"fwrite")||same(name,"write")))
    *result=n;
  else if (f->id==MAX_ENTRIES+4 && same(name,"fsync"))
    *result=0;
  else if((rambo||ghost||shooter) && same(name,"fgets")){
    if(!b || pos>=f->size)return 1;
    U count=f->size-pos;
    if(count>=b)count=b-1;
    if(count>1048576 || !glSpan(a,count+1))return 0;
    if(f->id==MAX_ENTRIES+10 || f->id==MAX_ENTRIES+11)
      memcpy(address(a),network[f->id-MAX_ENTRIES-6]+pos,count);
    else if(!readEntry(f->id,pos,address(a),count))return 0;
    U i=0;
    while(i<count && *address(a+i++)!=10){}
    *address(a+i)=0;f->pos+=i;*result=a;
  }
  else if((shooter==LGJ || shooter==LGJSP) && same(name,"fscanf") && pathIs(b,"%s %s %s %s")){
    // shaderList.txt uses four 1024-byte strings, separated by whitespace.
    B line[4096];
    U used=0,bytes=pos<f->size?f->size-pos:0;
    if(bytes>sizeof line)bytes=sizeof line;
    if(bytes && !readEntry(f->id,pos,line,bytes))return 0;
    for(U i=0;i<4;i++){
      while(used<bytes && (line[used]==32 || (line[used]>=9 && line[used]<=13)))used++;
      if(used==bytes){
        if(pos+used<f->size)return 0;
        if(!i)*result=~0u;
        break;
      }
      U start=used,dst=get(guestSp+12+i*4);
      while(used<bytes && line[used]!=32 && (line[used]<9 || line[used]>13))used++;
      U len=used-start;
      if((used==bytes && pos+used<f->size) || len>=1024 || !glSpan(dst,len+1))return 0;
      memcpy(address(dst),line+start,len);
      *address(dst+len)=0;
      *result=i+1;
    }
    f->pos+=used;
  }
  else if (same(name, "ftell") || ((shooter==VF5FS || shooter==VF5R) && same(name,"ftello64")))
    *result = pos;
  else if (same(name, "feof"))
    *result = pos >= f->size;
  else if (same(name, "ferror"))
    *result = 0;
  else if (same(name, "rewind"))
    handles[j].pos = 0;
  else if(gunGame && (same(name,"lseek")||same(name,"lseek64"))){
    int wide=same(name,"lseek64");
    U base=wide?boot.args[3]:n;
    uint64_t delta=wide?(b|((uint64_t)n<<32)):(uint64_t)(int32_t)b;
    uint64_t target=(base==2?f->size:base==1?pos:0)+delta;
    if(base>2 || target>(wide?0xffffffffull:0x7fffffffull))*result=~0u;
    else *result=f->pos=(U)target;
  }else if((shooter==VF5FS || shooter==VF5R) && same(name,"fseeko64")){
    U base=boot.args[3];
    uint64_t off=(base==2?f->size:base==1?pos:0)+(b|((uint64_t)n<<32));
    if(base>2 || off>f->size)*result=~0u;
    else{f->pos=(U)off;*result=0;}
  }else if (same(name, "fseek")) {
    U off = (n == 2 ? f->size : n == 1 ? pos : 0) + b;
    if (off > f->size)
      return 0;
    handles[j].pos = off;
  } else if (same(name, "fread") || same(name, "read")) {
    U dst = same(name, "read") ? b : a, width = same(name, "read") ? 1 : b;
    if (!width || pos>=f->size)
      return 1;
    U bytes = f->size - pos;
    if (n <= bytes / width)
      bytes = n * width;
    U count = bytes / width;
    if (!bytes)
      return 1;
    if (!((bytes <= sizeof image && dst - BASE <= sizeof image - bytes) ||
          (bytes <= sizeof stack && dst - STACK <= sizeof stack - bytes)))
      return 0;
    if(f->id==MAX_ENTRIES+10 || f->id==MAX_ENTRIES+11)
      memcpy(address(dst),network[f->id-MAX_ENTRIES-6]+pos,bytes);
    else if(f->id==MAX_ENTRIES+5)memcpy(address(dst),pciCard+pos,bytes);
    else if(f->id>MAX_ENTRIES && f->id<=MAX_ENTRIES+3)memcpy(address(dst),proc[f->id-MAX_ENTRIES-1]+pos,bytes);
    else if(!readEntry(f->id,pos,address(dst),bytes))return 0;
    if(f->adx==2){boot.voiceReads++;if(pos>=2048 && !boot.voiceStart)boot.voiceStart=boot.frames;boot.voiceEnd=pos+bytes;}
    if(f->adx)boot.adxReads+=bytes;
    if(f->adx==2)boot.voiceBytes+=bytes;
    if(f->adx==3)boot.bgmBytes+=bytes;
    handles[j].pos += bytes;
    *result = count;
  } else
    return 0;
  return 1;
}
