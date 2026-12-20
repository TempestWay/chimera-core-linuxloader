// Chimera mounts project files by unique basename. Save only names and offsets,
// never an open descriptor that could go stale after a cold restore.
typedef struct {
  char name[64];
  U size, pos;
} File;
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
    const char *base = path;
    for (const char *q = path; *q; q++)
      if (*q == '/') base = q + 1;
    if (!*base || base == path || *base == '.') return 0;
    for (U j = 0; j < 16; j++) {
      File *f = &handles[j];
      if (f->name[0]) continue;
      U len = 0;
      while (base[len]) len++;
      if (len >= sizeof f->name) return 0;
      long fd = __syscall2(2, (long)base, 0);
      if (fd < 0) {
        // With silent audio, an unmounted optional voice is a regular fopen failure.
        const char *prefix = "rom/adx/voice/";
        U n = 0;
        while (prefix[n] && path[n] == prefix[n]) n++;
        if (prefix[n]) return 0;
        *result = same(name,"open") ? ~0u : 0;
        return 1;
      }
      long size = __syscall3(8, fd, 0, 2);
      __syscall1(3, fd);
      if (size < 0 || size > 0x40000000) return 0;
      for (U i = 0; i <= len; i++) f->name[i] = base[i];
      f->size = size;
      f->pos = 0;
      if (*path == 's') boot.shaders++;
      *result = 100 + j;
      return 1;
    }
    return 0;
  }
  if (handle < 100 || handle >= 116 || !handles[handle - 100].name[0])
    return 0;
  U j = handle - 100, pos = handles[j].pos;
  File *f = &handles[j];
  if (same(name, "fclose") || same(name, "close"))
    f->name[0] = 0;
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
    long fd = __syscall2(2, (long)f->name, 0);
    if (fd < 0) return 0;
    long got = __syscall3(8, fd, pos, 0) == pos
                   ? __syscall3(0, fd, (long)address(dst), bytes) : -1;
    __syscall1(3, fd);
    if (got != bytes)
      return 0;
    handles[j].pos += bytes;
    *result = count;
  } else
    return 0;
  return 1;
}
