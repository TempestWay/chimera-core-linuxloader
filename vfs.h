// Save only the central directory index and read position per guest handle.
typedef struct { U id,size,pos,adx; } File;
enum { FILE_COUNT=96 };
static File handles[FILE_COUNT];
static int fileIO(const char *name, U *result) {
  U a = boot.args[0], b = boot.args[1], n = boot.args[2],
    handle = (same(name, "fread") || same(name,"fwrite")) ? boot.args[3] : a;
  // Cabinet diagnostics are virtual files. No shell or host device access.
  static const char *const reports[]={"1048576\n","NVIDIA\n","Creative\n"};
  static U report,offset;
  if(hotd && same(name,"popen")){
    offset=0;
    report=pathIs(a,"cat /proc/meminfo |grep MemTotal| awk '{print $2;}'")?0:
           *address(a)=='c'?1:2;
    *result=197;return 1;
  }
  if(hotd && same(name,"pclose") && a==197){*result=0;return 1;}
  if(hotd && same(name,"fread") && handle==197 && b){
    const char *s=reports[report];
    U i=0;
    while(i/b<n && s[offset])*address(a+i++)=s[offset++];
    *result=i/b;return 1;
  }
  static const char *const proc[]={"2.6.10_mvl40\n","78165360\n","ST3400832A\n"};
  static const char *const procPath[]={"/proc/sys/kernel/osrelease","/proc/ide/hdb/capacity","/proc/ide/hdb/model"};
  static int warning;
  int stat=hotd && same(name,"__xstat");
  if(stat || same(name, "fopen") || same(name,"fopen64") || same(name, "open")) {
    if(stat)a=b;
    for (U i = 0; i < 127; i++)
      if (!(boot.path[i] = *address(a + i)))
        break;
    const char *path = boot.path;
    if (path[0] == '.' && path[1] == '/') path += 2;
    if(hotd && path[0]=='.' && path[1]=='.' && path[2]=='/')path+=3;
    U id=lookupEntry(path);
    if(hotd && !id){
      const char *root="/usr/lib/boot/";
      U i=0;
      while(root[i] && root[i]==path[i])i++;
      if(!root[i])path+=i;
      char local[132]="elf/";
      for(i=0;i<127 && path[i];i++)local[4+i]=path[i];
      id=lookupEntry(local);
    }
    U len=0;
    if(hotd)for(U k=0;k<3;k++)if(same(path,procPath[k])){
      id=MAX_ENTRIES+1+k;
      while(proc[k][len])len++;
    }
    if(hotd && same(path,"/var/tmp/warning")){
      if(!stat && (same(name,"open")?(b&64):*address(b)=='w'))warning=1;
      if(warning)id=MAX_ENTRIES+4;
    }
    if(!id)return 0;
    if(id<=MAX_ENTRIES)len=entries[id-1].size;
    if(stat){
      for(U i=0;i<88;i+=4)put(n+i,0);
      put(n+16,0100644);put(n+20,1);put(n+44,len);
      *result=0;return 1;
    }
    for (U j=0;j<(hotd?FILE_COUNT:16);j++) {
      File *f=&handles[j];
      if(f->id)continue;
      f->id=id;
      f->size=len;
      f->pos=0;
      f->adx=1;
      for(U k=0;k<8;k++)if(path[k]!="rom/adx/"[k]){f->adx=0;break;}
      if(hotd && same(path,"fs/bgm/voice.afs"))f->adx=2;
      if(hotd && same(path,"fs/bgm/bgm.afs"))f->adx=3;
      if(f->adx && !hotd){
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
  if(handle<100 || handle>=100+FILE_COUNT || !handles[handle-100].id)return 0;
  U j=handle-100, pos=handles[j].pos;
  File *f=&handles[j];
  if(same(name,"fclose") || same(name,"close"))
    f->id=0;
  else if (f->id==MAX_ENTRIES+4 && (same(name,"fwrite")||same(name,"write")))
    *result=n;
  else if (f->id==MAX_ENTRIES+4 && same(name,"fsync"))
    *result=0;
  else if (same(name, "ftell"))
    *result = pos;
  else if (same(name, "feof"))
    *result = pos >= f->size;
  else if (same(name, "ferror"))
    *result = 0;
  else if (same(name, "rewind"))
    handles[j].pos = 0;
  else if(hotd && (same(name,"lseek")||same(name,"lseek64"))){
    int wide=same(name,"lseek64");
    U base=wide?boot.args[3]:n;
    uint64_t delta=wide?(b|((uint64_t)n<<32)):(uint64_t)(int32_t)b;
    uint64_t target=(base==2?f->size:base==1?pos:0)+delta;
    if(base>2 || target>0x7fffffff)*result=~0u;
    else *result=f->pos=(U)target;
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
    if(f->id>MAX_ENTRIES)memcpy(address(dst),proc[f->id-MAX_ENTRIES-1]+pos,bytes);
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
