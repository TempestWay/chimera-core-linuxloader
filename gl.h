#include "gl-bridge.h"
static KEEP chimera_gl_bridge_fn gpu;
API void SetGpuBridge(uint64_t fn) { gpu = (chimera_gl_bridge_fn)fn; }
static U screen, activeFbo, drawable, offscreen, offWidth, offHeight;
static U defaultTarget(void){return drawable==2?offscreen:screen;}
static int makeTarget(U *target,U width,U height) {
  if (!gpu)
    return 0;
  U names[2];
  struct {
    U count;
    U *out;
  } gen = {1, target};
  gpu(182, (uint64_t)&gen, 0, 0, 0, 0);
  U bind[] = {0x8d40, *target};
  gpu(109, (uint64_t)bind, 0, 0, 0, 0);
  gen.count = 2;
  gen.out = names;
  gpu(184, (uint64_t)&gen, 0, 0, 0, 0);
  for (U i = 0; i < 2; i++) {
    U rb[] = {0x8d41, names[i]},
      storage[] = {0x8d41, i ? 0x88f0 : 0x8058, width, height},
      attach[] = {0x8d40, i ? 0x821a : 0x8ce0, 0x8d41, names[i]};
    gpu(111, (uint64_t)rb, 0, 0, 0, 0);
    gpu(218, (uint64_t)storage, 0, 0, 0, 0);
    gpu(177, (uint64_t)attach, 0, 0, 0, 0);
  }
  U unbind[] = {0x8d41, 0};
  gpu(111, (uint64_t)unbind, 0, 0, 0, 0);
  activeFbo = *target;
  return *target && gpu(125, (uint64_t)bind, 0, 0, 0, 0) == 0x8cd5;
}
typedef struct {U viewport[4],scissor[4],test;} RectState;
static RectState rects[3];
static U restoreFB,restoreTexture;
static int makeScreen(void){
  drawable=1;
  rects[1]=(RectState){{0,0,640,480},{0,0,640,480},0};
  if(!makeTarget(&screen,640,480))return 0;
  struct {U n;U *out;} gen={1,&restoreFB};
  gpu(182,(uint64_t)&gen,0,0,0,0);
  gen.out=&restoreTexture;
  gpu(186,(uint64_t)&gen,0,0,0,0);
  return restoreFB && restoreTexture;
}
// GLX pbuffers use their own default framebuffer. A shadow pass must not
// overwrite the back buffer that Chimera reads at glutSwapBuffers.
static void loadRects(U id){
  RectState *rs=rects+id;
  gpu(267,(uint64_t)rs->viewport,0,0,0,0);
  gpu(221,(uint64_t)rs->scissor,0,0,0,0);
  U test=0xc11;
  gpu(rs->test?172:165,(uint64_t)&test,0,0,0,0);
}
static int switchTarget(U id){
  if(!id)return 1;
  if(id>2 || !gpu)return 0;
  if(id==2 && !offscreen && !makeTarget(&offscreen,offWidth,offHeight))return 0;
  if(!rects[id].viewport[2]){
    U w=id==2?offWidth:640,h=id==2?offHeight:480;
    rects[id]=(RectState){{0,0,w,h},{0,0,w,h},0};
  }
  drawable=id;
  activeFbo=defaultTarget();
  U bind[]={0x8d40,activeFbo};
  gpu(109,(uint64_t)bind,0,0,0,0);
  loadRects(id);
  return 1;
}
// Chimera restores guest RAM immediately but the retained GL color buffer
// still belongs to the frame before the load. Restore color without ticking
// the game. raw holds the original bottom-up BGRA, including alpha.
static void restoreColor(void){
  U all=0xfffff,store=1,scissor=0xc11;
  gpu(1000,(uint64_t)&all,0,0,0,0);
  gpu(1123,(uint64_t)&store,0,0,0,0);
  gpu(165,(uint64_t)&scissor,0,0,0,0);
  U unpack[]={0x88ec,0};
  gpu(104,(uint64_t)unpack,0,0,0,0);
  for(U name=0xcf2;name<=0xcf5;name++){
    U arg[]={name,name==0xcf5?4:0};
    gpu(211,(uint64_t)arg,0,0,0,0);
  }
  U tex[]={0xde1,restoreTexture};
  gpu(113,(uint64_t)tex,0,0,0,0);
  struct {U v[8];U *pixels;} upload={{0xde1,0,0x8058,640,480,0,0x80e1,0x1401},raw};
  gpu(227,(uint64_t)&upload,0,0,0,0);
  U rb[]={0x8ca8,restoreFB},db[]={0x8ca9,screen};
  gpu(109,(uint64_t)rb,0,0,0,0);
  gpu(109,(uint64_t)db,0,0,0,0);
  U attach[]={0x8ca8,0x8ce0,0xde1,restoreTexture,0};
  gpu(178,(uint64_t)attach,0,0,0,0);
  U blit[]={0,0,640,480,0,0,640,480,0x4000,0x2600};
  gpu(120,(uint64_t)blit,0,0,0,0);
  U back[]={0x8d40,activeFbo};
  gpu(109,(uint64_t)back,0,0,0,0);
  gpu(1121,0,0,0,0,0);
  gpu(997,0,0,0,0,0);
  loadRects(drawable);
}
static U glCalls;
static uint64_t checkedGL(U op, uint64_t ptr, U b, U c, U d, U e) {
  static int inside;
  static U pendingError;
  if (op == 188 && pendingError) {
    U err = pendingError;
    pendingError = 0;
    return err;
  }
  uint64_t result = gpu(op, ptr, b, c, d, e);
  if (op == 854)
    inside = 1;
  if (op == 899)
    inside = 0;
  if (!inside && op != 188) {
    U err = gpu(188, 0, 0, 0, 0, 0);
    if (err && !pendingError) {
      pendingError = err;
      boot.glErr = err;
      boot.glOp = op;
      boot.glArg = get(sp + 4);
      boot.glRet = get(sp);
    }
  }
  return result;
}
static int graphics(const char *name, U *result) {
  if (!gpu || name[0] != 'g' || name[1] != 'l')
    return 0;
  U a = get(sp + 4), b = get(sp + 8);
  static const struct {
    const char *name;
    U op;
    const char *layout;
  } table[] = {
#include "build/ops.inc"
  };
  _Alignas(8) B block[128] = {0};
  if (same(name, "glTexImage2D") || same(name, "glTexSubImage2D") ||
      same(name, "glCompressedTexImage2D")) {
    struct {
      U v[8];
      B *ptr;
    } args;
    for (U i = 0; i < 8; i++)
      args.v[i] = get(sp + 4 + i * 4);
    U sub = same(name, "glTexSubImage2D"),
      compressed = same(name, "glCompressedTexImage2D"), w = args.v[3 + sub],
      h = args.v[4 + sub], p = get(sp + (compressed ? 32 : 36));
    if (w > 4096 || h > 4096)
      return 0;
    U span = compressed ? args.v[6] : w * h * 16 + 8;
    if (p && (span > sizeof image || p - BASE > sizeof image - span)) {
      // ABC's depth-of-field filter builds an RGBA8 lookup row on the
      // i386 stack. One row has no inter-row padding. Check the whole row.
      if (compressed || sub || h != 1 || w == 0 || args.v[6] != 0x1908 ||
          args.v[7] != 0x1401 || p - STACK > sizeof stack - w * 4)
        return 0;
    }
    args.ptr = p ? address(p) : 0;
    if (!boot.error)
      checkedGL(compressed ? 317
                : sub      ? 232
                           : 227,
                (uint64_t)&args, 0, 0, 0, 0);
    glCalls++;
    return 1;
  }
  if (same(name, "glBindFramebufferEXT"))
    name = "glBindFramebuffer";
  if (same(name, "glCheckFramebufferStatusEXT"))
    name = "glCheckFramebufferStatus";
  if (same(name, "glFramebufferTexture2DEXT"))
    name = "glFramebufferTexture2D";
  if (same(name, "glBindRenderbufferEXT"))
    name = "glBindRenderbuffer";
  if (same(name, "glRenderbufferStorageEXT"))
    name = "glRenderbufferStorage";
  if (same(name, "glFramebufferRenderbufferEXT"))
    name = "glFramebufferRenderbuffer";
  static const struct {
    const char *name;
    U op, argc;
  } vectors[] = {{"glGetBufferParameterivARB", 385, 2},
                 {"glMaterialfv", 971, 2},
                 {"glLightModelfv", 949, 1},
                 {"glFogfv", 915, 1},
                 {"glNormal3fv", 983, 0},
                 {"glColor4fv", 882, 0},
                 {"glVertex4fv", 1105, 0},
                 {"glTexEnvfv", 1075, 2},
                 {"glVertexAttrib4fv", 289, 1},
                 {"glTexParameterfv", 229, 2},
                 {"glLoadTransposeMatrixf", 1128, 0},
                 {"glLoadMatrixf", 960, 0},
                 {"glMultMatrixf", 976, 0},
                 {"glMultTransposeMatrixf", 1130, 0},
                 {"glColor4ubv", 888, 0},
                 {"glLightfv", 953, 2},
                 {"glVertex3fv", 1097, 0},
                 {"glTexCoord2fv", 1053, 0},
                 {"glMultiTexCoord2fv", 1142, 1},
                 {"glProgramEnvParameter4fvARB", 1262, 2},
                 {"glProgramLocalParameter4fvARB", 1266, 2},
                 {"glGetTexLevelParameteriv", 440, 3},
                 {"glProgramStringARB", 1267, 3}};
  for (U i = 0; i < sizeof vectors / sizeof vectors[0]; i++)
    if (same(name, vectors[i].name)) {
      U count = vectors[i].argc, p = get(sp + 4 + 4 * count),
        span = vectors[i].op == 1267 ? get(sp + 12) : 64;
      if (!span || span > sizeof image ||
          !((p - BASE <= sizeof image - span) ||
            (span <= sizeof stack && p - STACK <= sizeof stack - span)))
        return 0;
      struct {
        U values[4];
        B *ptr;
      } args = {{a, b, get(sp + 12), 0}, address(p)};
      if (count < 3) {
        args.values[2] = a;
        args.values[3] = b;
      }
      if (!boot.error)
        checkedGL(vectors[i].op,
                  (uint64_t)&args + (count == 0  ? 16
                                     : count < 3 ? 8
                                                 : 0),
                  0, 0, 0, 0);
      glCalls++;
      return 1;
    }
  if (same(name, "glBindBufferARB"))
    name = "glBindBuffer";
  if (same(name, "glIsBufferARB"))
    name = "glIsBuffer";
  // ABC cycles three 16x16 BGRA readback buffers for automatic gain.
  // Keep their backing bytes in i386 memory so no host pointer reaches ABC.
  static U packId,packNames[8],packAddr;
  if(same(name,"glBindBuffer") && a==0x88eb){
    packId=b;
    if(!b)return 1;
    if(!packAddr){
      if(heap-BASE>sizeof image-8208)return 0;
      packAddr=(heap+15)&~15u;heap=packAddr+8192;
    }
    for(int i=0;i<8;i++)if(!packNames[i]||packNames[i]==b){packNames[i]=b;return 1;}
    return 0;
  }
  if(packId && (a==0x88eb || same(name,"glReadPixels"))){
    U i=0;while(i<8&&packNames[i]!=packId)i++;
    if(i==8)return 0;
    U dst=packAddr+1024*i;
    if(same(name,"glBufferData")&&b==1024&&!get(sp+12))return 1;
    if(same(name,"glMapBuffer")&&b==0x88b8){*result=dst;return 1;}
    if(same(name,"glUnmapBuffer")){*result=1;return 1;}
    if(same(name,"glReadPixels")&&get(sp+12)==16&&get(sp+16)==16&&get(sp+20)==0x80e1&&get(sp+24)==0x1401&&!get(sp+28)){
      struct {U x,y,w,h,format,type;B *p;} args={a,b,16,16,0x80e1,0x1401,address(dst)};
      checkedGL(217,(uint64_t)&args,0,0,0,0);glCalls++;return 1;
    }
    return 0;
  }
  if (same(name, "glBufferData") || same(name, "glBufferDataARB")) {
    U ptr = get(sp + 12);
    if (b > 64 * 1024 * 1024 ||
        (ptr && ptr - BASE > sizeof image - b &&
         !(b <= sizeof stack && ptr - STACK <= sizeof stack - b)))
      return 0;
    struct {
      U target;
      uint64_t size;
      B *p;
      U usage;
    } args = {a, b, ptr ? address(ptr) : 0, get(sp + 16)};
    gpu(121, (uint64_t)&args, 0, 0, 0, 0);
    glCalls++;
    return 1;
  }
  // Accept offsets into buffer objects only, never raw client pointers.
  static U vertexBuffer, indexBuffer, arrayConfigured;
  if (same(name, "glBindBuffer")) {
    if (a == 0x8892)
      vertexBuffer = b;
    if (a == 0x8893)
      indexBuffer = b;
  }
  if (same(name, "glEnableVertexAttribArrayARB"))
    name = "glEnableVertexAttribArray";
  if (same(name, "glDisableVertexAttribArrayARB"))
    name = "glDisableVertexAttribArray";
  if (same(name, "glClientActiveTextureARB"))
    name = "glClientActiveTexture";
  U pointerOp = same(name, "glVertexPointer")            ? 1125
                : same(name, "glTexCoordPointer")        ? 1124
                : same(name, "glColorPointer")           ? 1112
                : same(name, "glNormalPointer")          ? 1120
                : same(name, "glVertexAttribPointerARB") ? 266
                : same(name, "glDrawElements")           ? 170
                                                         : 0;
  if (pointerOp) {
    U count = pointerOp == 266 ? 5 : pointerOp == 1120 ? 2 : 3;
    U offset = get(sp + 4 + count * 4);
    if(pointerOp==170 && !indexBuffer){
      U type=get(sp+12),size=type==0x1403?2:type==0x1405?4:type==0x1401?1:0;
      if(!size||!b||b>1048576||offset-BASE>sizeof image-b*size)return 0;
      struct {U mode,n,type; B *indices;} draw={a,b,type,address(offset)};
      checkedGL(170,(uint64_t)&draw,0,0,0,0);
      glCalls++;return 1;
    }
    if (!(pointerOp == 170 ? indexBuffer : vertexBuffer) || offset >= 0x4000000)
      return 0;
    for (U i = 0; i < count; i++)
      ((U *)block)[i] = get(sp + 4 + 4 * i);
    ((uint64_t *)block)[(count + 1) / 2] = offset;
    checkedGL(pointerOp, (uint64_t)block, 0, 0, 0, 0);
    // glVertexPointer captures the buffer binding. Particle draws may unbind
    // ARRAY_BUFFER afterwards without losing the configured vertex array.
    if (pointerOp == 1125 || (pointerOp == 266 && a == 0))
      arrayConfigured = 1;
    glCalls++;
    return 1;
  }
  if (same(name, "glDrawArrays") && (vertexBuffer || arrayConfigured)) {
    if (b > 0x3ffffff || get(sp+12) > 0x4000000 - b) return 0;
    U args[] = {a, b, get(sp + 12)};
    checkedGL(168, (uint64_t)args, 0, 0, 0, 0);
    glCalls++;
    return 1;
  }
  U code = 0;
  for (U i = 0; i < sizeof table / sizeof table[0]; i++) {
    if (!same(name, table[i].name))
      continue;
    code = table[i].op;
    U pos = 0, src = sp + 4;
    for (const char *s = table[i].layout; *s; s++) {
      U width = *s - '0';
      pos = (pos + width - 1) & ~(width - 1);
      for (U j = 0; j < width; j++)
        block[pos++] = *address(src + j);
      src += width == 8 ? 8 : 4;
    }
    break;
  }
  // ABC uses a square working viewport on the main target during aircraft selection.
  // Leave render-to-texture passes and small utility viewports unchanged.
  if ((code==267 || code==221) && activeFbo==screen && get(sp+12)==1024 && get(sp+16)==1024) {
    ((U*)block)[2]=640; ((U*)block)[3]=480;
  }
  if(code==267||code==221){
    RectState *rs=rects+drawable;
    memcpy(code==267?rs->viewport:rs->scissor,block,16);
  }
  if((code==172||code==165)&&a==0xc11)rects[drawable].test=code==172;
  if (code == 109) {
    activeFbo = b ? b : defaultTarget();
    ((U *)block)[1] = activeFbo;
  }
  if ((code == 216 || same(name, "glDrawBuffer")) && activeFbo == defaultTarget() &&
      (a == 0x404 || a == 0x405)) {
    code = code ? code : 352;
    ((U *)block)[0] = 0x8ce0;
  }
  if (!code) {
    U len = 0;
    if (same(name, "glGetIntegerv"))
      code = 190;
    if (same(name, "glGetFloatv"))
      code = 189;
    if (same(name, "glGetBooleanv"))
      code = 383;
    if (code)
      len = 64;
    else {
      if (same(name, "glGenTextures"))
        code = 186;
      if (same(name, "glGenFramebuffersEXT"))
        code = 182;
      if (same(name, "glGenProgramsARB"))
        code = 1247;
      if (same(name, "glGenFencesNV"))
        return 0;
      if (same(name, "glGenBuffersARB") || same(name, "glGenBuffers"))
        code = 179;
      if (same(name, "glDeleteBuffersARB") || same(name, "glDeleteBuffers"))
        code = 152;
      if (same(name, "glDeleteTextures"))
        code = 160;
      if (same(name, "glDeleteProgramsARB"))
        code = 1244;
      if (same(name, "glDeleteFramebuffersEXT"))
        code = 153;
      if (same(name, "glDeleteRenderbuffersEXT"))
        code = 156;
      if (same(name, "glGenRenderbuffersEXT"))
        code = 184;
      if (!code || a > 4096)
        return 0;
      len = a * 4;
    }
    B *data = address(b);
    if (boot.error || !len ||
        !((len <= sizeof image && b - BASE <= sizeof image - len) ||
          (len <= sizeof stack && b - STACK <= sizeof stack - len)))
      return 0;
    struct {
      U key;
      B *dst;
    } args = {a, data};
    if (!boot.error)
      checkedGL(code, (uint64_t)&args, 0, 0, 0, 0);
    if (code == 190 && a == 0x8ca6 && get(b) == defaultTarget())
      put(b, 0);
  } else if (!boot.error)
    *result = checkedGL(code, (uint64_t)block, 0, 0, 0, 0);
  glCalls++;
  return 1;
}
