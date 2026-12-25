// Save only the central directory index and read position per guest handle.
typedef struct { U id,size,pos,adx; } File;
static File handles[16];
static int fileIO(const char *name, U *result) {
  U a = boot.args[0], b = boot.args[1], n = boot.args[2],
    handle = same(name, "fread") ? boot.args[3] : a;
  if (same(name, "fopen") || same(name, "open")) {
    for (U i = 0; i < 127; i++)
      if (!(boot.path[i] = *address(a + i)))
        break;
    const char *path = boot.path;
    if (path[0] == '.' && path[1] == '/') path += 2;
    U id=lookupEntry(path);
    if (!id) return 0;
    for (U j=0;j<16;j++) {
      File *f=&handles[j];
      if(f->id)continue;
      f->id=id;
      f->size=entries[id-1].size;
      f->pos=0;
      f->adx=1;
      for(U k=0;k<8;k++)if(path[k]!="rom/adx/"[k]){f->adx=0;break;}
      if(f->adx){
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
  if(handle<100 || handle>=116 || !handles[handle-100].id)return 0;
  U j=handle-100, pos=handles[j].pos;
  File *f=&handles[j];
  if(same(name,"fclose") || same(name,"close"))
    f->id=0;
  else if (same(name, "ftell"))
    *result = pos;
  else if (same(name, "feof"))
    *result = pos >= f->size;
  else if (same(name, "ferror"))
    *result = 0;
  else if (same(name, "rewind"))
    handles[j].pos = 0;
  else if (same(name, "fseek")) {
    U off = (n == 2 ? f->size : n == 1 ? pos : 0) + b;
    if (off > f->size)
      return 0;
    handles[j].pos = off;
  } else if (same(name, "fread") || same(name, "read")) {
    U dst = same(name, "read") ? b : a, width = same(name, "read") ? 1 : b;
    if (!width)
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
    if(!readEntry(f->id,pos,address(dst),bytes))return 0;
    if(f->adx)boot.adxReads+=bytes;
    if(f->adx==2)boot.voiceBytes+=bytes;
    if(f->adx==3)boot.bgmBytes+=bytes;
    handles[j].pos += bytes;
    *result = count;
  } else
    return 0;
  return 1;
}
