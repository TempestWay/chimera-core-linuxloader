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
  rects[1]=(RectState){{0,0,SURFACE_W,VIDEO_H},{0,0,SURFACE_W,VIDEO_H},0};
  if(!makeTarget(&screen,SURFACE_W,VIDEO_H))return 0;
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
    U w=id==2?offWidth:VIDEO_W,h=id==2?offHeight:VIDEO_H;
    rects[id]=(RectState){{0,0,w,h},{0,0,w,h},0};
  }
  drawable=id;
  activeFbo=defaultTarget();
  U bind[]={0x8d40,activeFbo};
  gpu(109,(uint64_t)bind,0,0,0,0);
  loadRects(id);
  return 1;
}
// Text and HUD atlases are modified in place. A retained GL context
// otherwise shows later glyphs after a rewind. Save bounded, tightly
// packed subimages in guest memory and replay them in insertion order.
enum { PATCH_COUNT=512, PATCH_BYTES=4<<20 };
typedef struct { U texture,offset,size,args[8]; } TexturePatch;
static TexturePatch patches[PATCH_COUNT];
static B patchBytes[PATCH_BYTES];
static U patchCursor,patchOffset;
static U glInt(U key){
  U value=0;
  struct { U key; U *dst; } q={key,&value};
  gpu(190,(uint64_t)&q,0,0,0,0);
  return value;
}
static void forgetTexture(U texture){
  for(U i=0;i<PATCH_COUNT;i++)
    if(patches[i].texture==texture)patches[i].texture=0;
}
static void rememberPatch(const U *v,const B *pixels){
  if(v[0]!=0xde1 || v[1] || !v[4] || !v[5] || v[7]!=0x1401)return;
  U channels=v[6]==0x1908||v[6]==0x80e1?4:v[6]==0x1907||v[6]==0x80e0?3:
             v[6]==0x1906||v[6]==0x1909||v[6]==0x1903?1:v[6]==0x190a?2:0;
  U row=channels*v[4],size=row*v[5];
  if(!size||size>PATCH_BYTES||glInt(0x88ef)||glInt(0xcf2)||glInt(0xcf3)||glInt(0xcf4))return;
  U texture=glInt(0x8069),align=glInt(0xcf5);
  if(!texture||!align||align>8)return;
  U pitch=(row+align-1)&~(align-1);
  if(patchOffset+size>PATCH_BYTES)patchOffset=0;
  for(U i=0;i<PATCH_COUNT;i++){
    TexturePatch *p=patches+i;
    if(!p->texture)continue;
    if((p->offset<patchOffset+size && patchOffset<p->offset+p->size) ||
       (p->texture==texture && p->args[2]==v[2] && p->args[3]==v[3] &&
        p->args[4]==v[4] && p->args[5]==v[5]))p->texture=0;
  }
  TexturePatch *p=patches+patchCursor;
  patchCursor=(patchCursor+1)%PATCH_COUNT;
  p->texture=texture;p->offset=patchOffset;p->size=size;
  memcpy(p->args,v,sizeof p->args);
  for(U y=0;y<v[5];y++)memcpy(patchBytes+patchOffset+y*row,pixels+y*pitch,row);
  patchOffset+=size;
  boot.textureUpdates++;
}
static void restorePatches(void){
  U alignment[]={0xcf5,1};
  gpu(211,(uint64_t)alignment,0,0,0,0);
  for(U i=0;i<PATCH_COUNT;i++){
    TexturePatch *p=patches+(patchCursor+i)%PATCH_COUNT;
    if(!p->texture||!gpu(485,(uint64_t)&p->texture,0,0,0,0))continue;
    U bind[]={0xde1,p->texture};
    gpu(113,(uint64_t)bind,0,0,0,0);
    struct { U args[8]; B *pixels; } update;
    memcpy(update.args,p->args,sizeof update.args);
    update.pixels=patchBytes+p->offset;
    gpu(232,(uint64_t)&update,0,0,0,0);
  }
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
  if(gunGame && boot.textureUpdates)restorePatches();
  U tex[]={0xde1,restoreTexture};
  gpu(113,(uint64_t)tex,0,0,0,0);
  struct {U v[8];U *pixels;} upload={{0xde1,0,0x8058,SURFACE_W,VIDEO_H,0,0x80e1,0x1401},raw};
  gpu(227,(uint64_t)&upload,0,0,0,0);
  U rb[]={0x8ca8,restoreFB},db[]={0x8ca9,screen};
  gpu(109,(uint64_t)rb,0,0,0,0);
  gpu(109,(uint64_t)db,0,0,0,0);
  U attach[]={0x8ca8,0x8ce0,0xde1,restoreTexture,0};
  gpu(178,(uint64_t)attach,0,0,0,0);
  U blit[]={0,0,SURFACE_W,VIDEO_H,0,0,SURFACE_W,VIDEO_H,0x4000,0x2600};
  gpu(120,(uint64_t)blit,0,0,0,0);
  U back[]={0x8d40,activeFbo};
  gpu(109,(uint64_t)back,0,0,0,0);
  gpu(1121,0,0,0,0,0);
  gpu(997,0,0,0,0,0);
  loadRects(drawable);
}
static U glCalls;
static uint64_t checkedGL(U op, uint64_t ptr, U b, U c, U d, U e) {
  if(shooter==VT3){
    static U fp,f[2048],vp;
    if(op==1243){if(*(U*)ptr==0x8620)vp=((U*)ptr)[1];else fp=((U*)ptr)[1];}
    if(op==1267 && *(U*)ptr==0x8804 && fp<2048 && ((U*)ptr)[2]>10){
      B *t=*(B**)(ptr+16)+((U*)ptr)[2]-10;
      if(*t=='#')for(U i=0;i<8;i++)if(t[i+1]=='1')f[fp]|=1u<<i;
    }
    if(op==170 && vp>100 && fp<2048){
      if(boot.frames==1700 && activeFbo==screen){
        U row[24]={0x7310000c,vp,fp,f[fp],glInt(0x8069),((U*)ptr)[1]};
        memcpy(boot.log[boot.logCount++%48],row,sizeof row);
      }
      if(boot.frames>=1550 && boot.frames<1610 && fp==229)return 0;
      if(boot.frames>=1610 && boot.frames<1660 && fp==232)return 0;
      if(boot.frames>=1660 && boot.frames<1760 && (f[fp]&1)==0)return 0;
    }
  }
  // The driver keeps the error until glGetError. Polling after each
  // call doubles the number of crossings on HOTD4's immediate renderer.
  // SBXX uploads skinning matrices in consecutive triples starting at
  // env[32]. Some simulated joints produce coefficients near 1e24.
  // Use the corresponding row of the preceding joint for these outliers
  // so a broken attachment cannot cover the arena or poison auto-exposure.
  if(shooter==VF5FS && (op==1262 || op==1261)){
    const U *args=(const U*)ptr;
    if(args[0]==0x8620 && args[1]>=32 && args[1]<224){
      static U rows[3][4],next;
      U slot=(args[1]-32)%3;
      const U *v=op==1261?args+2:*(const U**)(ptr+8);
      if(args[1]==32 || args[1]!=next){
        memset(rows,0,sizeof rows);
        for(U i=0;i<3;i++)rows[i][i]=0x3f800000;
      }
      next=args[1]+1;
      for(U i=0;i<4;i++)if((v[i]&0x7fffffff)>0x47800000){
        struct {U target,index;U *value;} safe={args[0],args[1],rows[slot]};
        return gpu(1262,(uint64_t)&safe,b,c,d,e);
      }
      memcpy(rows[slot],v,16);
    }
  }
  if(gunGame)return gpu(op,ptr,b,c,d,e);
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
static int glSpan(U ptr,U n){
  return (n<=sizeof image && ptr-BASE<=sizeof image-n) ||
         (n<=sizeof stack && ptr-STACK<=sizeof stack-n);
}
#define MIXED_ARRAYS (ghost || shooter==OR2 || shooter==VT3 || ((shooter==VF5 || shooter==VF5FS || shooter==VF5R) && !testBoot))
static U texUnit,ghostClients,ghostReady,ghostEnabled;
// The guest can enable an array before supplying its pointer. Never
// submit an enabled null client pointer to the host compatibility driver.
static void syncGhostArrays(void){
  static const U keys[]={0x8074,0x8075,0x8076,0x845e,0x8457};
  U next=ghostClients&ghostReady;
  U diff=next^ghostEnabled;
  if(!diff)return;
  for(U i=0;i<29;i++)if(diff&(1u<<i)){
    U key=i<5?keys[i]:i<13?0x8078:i-13;
    U on=next&(1u<<i);
    if(i>=5&&i<13){
      U unit=0x84c0+i-5;
      checkedGL(1126,(uint64_t)&unit,0,0,0,0);
    }
    checkedGL(i<13?(on?1115:1113):(on?173:166),(uint64_t)&key,0,0,0,0);
  }
  if(diff&0x1fe0){
    U unit=0x84c0+texUnit;
    checkedGL(1126,(uint64_t)&unit,0,0,0,0);
  }
  ghostEnabled=next;
}
// Resolve common calls before scanning the general runtime and GL tables.
// boot.args holds five i386 words. Other layouts still need marshalling.
static int fastGL(const char *name,U *result){
  if(!gpu || boot.error)return 0;
  U op=0;
  if(same(name,"glVertex3fv")||same(name,"glLoadMatrixf")||same(name,"glTexCoord2fv")){
    U p=boot.args[0];
    if(!glSpan(p,64))return 0;
    B *ptr=address(p);
    op=name[2]=='V'?1097:name[2]=='L'?960:1053;
    checkedGL(op,(uint64_t)&ptr,0,0,0,0);
    glCalls++;
    return 1;
  }
  switch(name[2]){
    case 'C':
      if(same(name,"glClientActiveTexture")||same(name,"glClientActiveTextureARB")){
        U unit=boot.args[0];
        if(unit>=0x84c0 && unit<0x84c8)texUnit=unit-0x84c0;
        op=1126;
      }else if(same(name,"glColor4ub")||same(name,"glColorMask")){
        B args[4];for(U i=0;i<4;i++)args[i]=boot.args[i];
        *result=checkedGL(name[7]=='4'?887:135,(uint64_t)args,0,0,0,0);
        glCalls++;return 1;
      }
      break;
    case 'M':
      if(same(name,"glMatrixMode"))op=974;
      else if(same(name,"glMultiTexCoord2f")||same(name,"glMultiTexCoord2fARB"))op=1141;
      break;
    case 'F':if(same(name,"glFogf"))op=914;break;
    case 'L':
      if(same(name,"glLoadIdentity"))op=958;
      else if(same(name,"glLightModeli"))op=950;
      break;
    case 'P':
      if(same(name,"glPushMatrix"))op=1001;
      else if(same(name,"glPopMatrix"))op=998;
      break;
    case 'U':
      if(same(name,"glUseProgram")||same(name,"glUseProgramObjectARB"))op=264;
      else if(same(name,"glUniform1i")||same(name,"glUniform1iARB"))op=239;
      else if(same(name,"glUniform1f")||same(name,"glUniform1fARB"))op=238;
      break;
    case 'B':
      if(same(name,"glBindTexture"))op=113;
      else if(same(name,"glBlendFunc"))op=118;
      else if(same(name,"glBegin"))op=854;
      break;
    case 'A':
      if(same(name,"glActiveTexture")||same(name,"glActiveTextureARB"))op=100;
      break;
    case 'D':
      if(same(name,"glDisable") && boot.args[0]!=0xc11)op=165;
      else if(same(name,"glDepthFunc"))op=162;
      else if(same(name,"glDepthMask"))op=163;
      else if(same(name,"glDisableClientState"))op=1113;
      else if(same(name,"glDisableVertexAttribArray")||same(name,"glDisableVertexAttribArrayARB"))op=166;
      break;
    case 'E':
      if(same(name,"glEnable") && boot.args[0]!=0xc11)op=172;
      else if(same(name,"glEnd"))op=899;
      else if(same(name,"glEnableClientState"))op=1115;
      else if(same(name,"glEnableVertexAttribArray")||same(name,"glEnableVertexAttribArrayARB"))op=173;
      break;
    case 'T':
      if(same(name,"glTexParameteri"))op=230;
      else if(same(name,"glTexParameterf"))op=228;
      else if(same(name,"glTexEnvf"))op=1074;
      else if(same(name,"glTexEnvi"))op=1076;
      break;
    case 'G':if(same(name,"glGetError"))op=188;break;
  }
  if(!op)return 0;
  if(MIXED_ARRAYS && (op==1113||op==1115||op==166||op==173)){
    U key=boot.args[0];
    U i=(op==166||op==173)?13+key:key==0x8074?0:key==0x8075?1:
      key==0x8076?2:key==0x845e?3:key==0x8457?4:key==0x8078?5+texUnit:31;
    if(i<29){
      if(op==1113||op==166){
        ghostClients&=~(1u<<i);
        if(ghostEnabled&(1u<<i)){
          checkedGL(op,(uint64_t)&key,0,0,0,0);
          ghostEnabled&=~(1u<<i);
        }
      }
      else ghostClients|=1u<<i;
      *result=0;
      return 1;
    }
  }
  *result=checkedGL(op,(uint64_t)boot.args,0,0,0,0);
  glCalls++;
  return 1;
}
#include "ghost_gl.h"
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
  U pointerOp = same(name, "glSecondaryColorPointer") ? 1184
                : same(name,"glFogCoordPointer") ? 1163
                : same(name, "glVertexPointer")            ? 1125
                : same(name, "glTexCoordPointer")        ? 1124
                : same(name, "glColorPointer")           ? 1112
                : same(name, "glNormalPointer")          ? 1120
                : (same(name, "glVertexAttribPointerARB") || same(name,"glVertexAttribPointer")) ? 266
                : same(name, "glDrawElements")           ? 170
                                                         : 0;
  if(gunGame && pointerOp)goto arraysAndDraw;
  if(same(name,"glDrawBuffers")||same(name,"glDrawBuffersARB")){
    U targets[16]={0};
    if(a>16 || (a && !glSpan(b,4*a)))return 0;
    for(U i=0;i<a;i++){
      U v=get(b+4*i);
      targets[i]=activeFbo==defaultTarget() && (v==0x404 || v==0x405)?0x8ce0:v;
    }
    struct {U count;U *targets;} args={a,targets};
    checkedGL(169,(uint64_t)&args,0,0,0,0);glCalls++;return 1;
  }
  if(same(name,"glMultiDrawElementsEXT")||same(name,"glMultiDrawElements")){
    U type=get(sp+12),indices=get(sp+16),n=get(sp+20),old=sp;
    if(!n)return 1;
    if(n>65536||!glSpan(b,4*n)||!glSpan(indices,4*n))return 0;
    // Replay each subdraw with the same range validation as DrawElements.
    sp-=32;put(sp,get(old));put(sp+4,a);put(sp+12,type);
    int ok=1;
    for(U i=0;i<n&&!boot.error&&ok;i++){
      U count=get(b+4*i);if(!count)continue;
      put(sp+8,count);put(sp+16,get(indices+4*i));
      ok=graphics("glDrawElements",result);
    }
    sp=old;return ok&&!boot.error;
  }
  if(shooter==OR2 && prefix(name,"glRasterPos"))newRaster=1;
  if(PAD_GAME || (shooter && shooter<=LGJSP)){
    if(PAD_GAME && same(name,"glProgramParameter4fvNV"))name="glProgramEnvParameter4fvARB";
    if(PAD_GAME && same(name,"glProgramParameter4fNV"))name="glProgramEnvParameter4fARB";
    if(same(name,"glProgramParameters4fvNV")){
      U count=get(sp+12),data=get(sp+16);
      if(!count)return 1;
      if((a!=0x8620 && a!=0x8804) || b>=1024 || count>1024-b || !glSpan(data,count*16))return 0;
      // Emit one ARB environment vector per NV register.
      for(U i=0;i<count;i++){
        struct {U target,index;B *value;} args={a,b+i,address(data+16*i)};
        checkedGL(1262,(uint64_t)&args,0,0,0,0);
        glCalls++;
      }
      return 1;
    }
    static const struct {const char *alias,*base;} extensions[]={
      {"glGenProgramsNV","glGenProgramsARB"},{"glDeleteProgramsNV","glDeleteProgramsARB"},
      {"glGenOcclusionQueriesNV","glGenQueries"},{"glGetOcclusionQueryuivNV","glGetQueryObjectuiv"},
      {"glClampColorARB","glClampColor"},
      {"glBlendColorEXT","glBlendColor"},{"glBlendEquationEXT","glBlendEquation"},
      {"glBlendEquationSeparateEXT","glBlendEquationSeparate"},{"glBlendFuncSeparateEXT","glBlendFuncSeparate"},
      {"glCompressedTexImage2DARB","glCompressedTexImage2D"},
      {"glGenQueriesARB","glGenQueries"},{"glDeleteQueriesARB","glDeleteQueries"},
      {"glBeginQueryARB","glBeginQuery"},{"glEndQueryARB","glEndQuery"},
      {"glGetQueryObjectuivARB","glGetQueryObjectuiv"}
    };
    for(U j=0;j<sizeof extensions/sizeof *extensions;j++)
      if(same(name,extensions[j].alias)){name=extensions[j].base;break;}
    if(same(name,"glDrawRangeElements")){
      U prev=sp;sp-=32;put(sp+4,a);put(sp+8,boot.args[3]);put(sp+12,boot.args[4]);put(sp+16,get(prev+24));
      int ok=graphics("glDrawElements",result);sp=prev;return ok;
    }
  }
  if(ghost && same(name,"glPointParameterfARB"))name="glPointParameterf";
  if(same(name,"glActiveTextureARB"))name="glActiveTexture";
  if(same(name,"glSecondaryColor3fvEXT"))name="glSecondaryColor3fv";
  if(same(name,"glMultiTexCoord2fvARB"))name="glMultiTexCoord2fv";
  if(same(name,"glMultiTexCoord4fvARB"))name="glMultiTexCoord4fv";
  if(gunGame){
    // The guest arrays are streamed into VBOs per draw, so ignore lock hints.
    if(same(name,"glLockArraysEXT")||same(name,"glUnlockArraysEXT"))return 1;
    static const struct {const char *arb,*core;} aliases[]={
      {"glGetAttribLocation","glGetAttribLocationARB"},
      {"glBindAttribLocation","glBindAttribLocationARB"},
      {"glUniform2fv","glUniform2fvARB"},
      {"glUniform3fv","glUniform3fvARB"},
      {"glUniform4fv","glUniform4fvARB"},
      {"glUniformMatrix4fv","glUniformMatrix4fvARB"},
      {"glUniformMatrix3fv","glUniformMatrix3fvARB"},
      {"glUniformMatrix2fv","glUniformMatrix2fvARB"},
      {"glCreateProgramObjectARB","glCreateProgram"},{"glCreateShaderObjectARB","glCreateShader"},
      {"glAttachObjectARB","glAttachShader"},{"glDetachObjectARB","glDetachShader"},
      {"glCompileShaderARB","glCompileShader"},{"glLinkProgramARB","glLinkProgram"},
      {"glValidateProgramARB","glValidateProgram"},{"glUseProgramObjectARB","glUseProgram"},
      {"glUniform1iARB","glUniform1i"},{"glUniform1fARB","glUniform1f"},
      {"glUniform2fARB","glUniform2f"},{"glUniform3fARB","glUniform3f"},{"glUniform4fARB","glUniform4f"}
    };
    for(U i=0;i<sizeof aliases/sizeof aliases[0];i++)
      if(same(name,aliases[i].arb)){name=aliases[i].core;break;}
    if(same(name,"glShaderSourceARB")||same(name,"glShaderSource")){
      U array=get(sp+12),lengths=get(sp+16);
      const B *strings[128];int sizes[128];
      if(b>128)return 0;
      for(U i=0;i<b;i++){
        U ptr=get(array+i*4);
        int len=lengths?(int)get(lengths+i*4):-1;
        if(ptr-BASE>=sizeof image)return 0;
        U room=sizeof image-(ptr-BASE);
        strings[i]=address(ptr);
        if(len<0){
          len=0;
          while(len<room && strings[i][len])len++;
          if(len==room)return 0;
        }
        if(len>room)return 0;
        sizes[i]=len;
      }
      struct {U shader,count;const B **src;int *lens;} args={a,b,strings,sizes};
      checkedGL(223,(uint64_t)&args,0,0,0,0);return 1;
    }
    if(same(name,"glGetObjectParameterivARB")||same(name,"glDeleteObjectARB")||same(name,"glGetInfoLogARB")){
      U program=checkedGL(479,(uint64_t)&a,0,0,0,0);
      if(same(name,"glDeleteObjectARB"))name=program?"glDeleteProgram":"glDeleteShader";
      else if(same(name,"glGetObjectParameterivARB")){
        U ptr=get(sp+12);
        struct {U obj,key;B *dst;} args={a,b,address(ptr)};
        if(boot.error)return 0;
        if(b==0x8b4e)put(ptr,program?0x8b40:0x8b48);
        else checkedGL(program?193:197,(uint64_t)&args,0,0,0,0);return 1;
      }else{
        U len=get(sp+12),ptr=get(sp+16);
        if(b>65536 || !(ptr-BASE<=sizeof image-b || ptr-STACK<=sizeof stack-b))return 0;
        struct {U obj,size;B *len,*log;} args={a,b,len?address(len):0,address(ptr)};
        if(boot.error)return 0;
        checkedGL(program?192:196,(uint64_t)&args,0,0,0,0);return 1;
      }
    }
    if(same(name,"glBindAttribLocationARB")){
      struct {U obj,index;B *name;} args={a,b,address(get(sp+12))};
      if(boot.error)return 0;
      checkedGL(103,(uint64_t)&args,0,0,0,0);return 1;
    }
    if(same(name,"glGetUniformLocationARB")||same(name,"glGetUniformLocation")||same(name,"glGetAttribLocationARB")){
      struct {U obj;B *name;} args={a,address(b)};
      if(boot.error)return 0;
      *result=checkedGL(same(name,"glGetAttribLocationARB")?382:204,(uint64_t)&args,0,0,0,0);return 1;
    }
  }
  if(same(name,"glPixelMapusv")){
    U ptr=get(sp+12);
    if(!b || b>65536 || ptr-BASE>sizeof image-2*b)return 0;
    struct {U map,size; B *data;} args={a,b,address(ptr)};
    checkedGL(992,(uint64_t)&args,0,0,0,0);
    glCalls++;return 1;
  }

  if((shooter==VF5 || shooter==VF5FS || shooter==VF5R) && same(name,"glTexImage1D")){
    struct {U v[7];B *pixels;} tex;
    for(U i=0;i<7;i++)tex.v[i]=get(sp+4+4*i);
    U width=tex.v[3],p=get(sp+32);
    // SBXX supplies a stack-backed GL_LUMINANCE_ALPHA table of float pairs.
    U stride=tex.v[5]==0x190a && tex.v[6]==0x1406?8:16;
    if(width>16384 || (p && !glSpan(p,width*stride)))return 0;
    tex.pixels=p?address(p):0;
    checkedGL(537,(uint64_t)&tex,0,0,0,0);glCalls++;return 1;
  }
  if((shooter==VF5 || shooter==VF5FS || shooter==VF5R) && same(name,"glCompressedTexSubImage2D")){
    struct {U v[8];B *pixels;} tex;
    for(U i=0;i<8;i++)tex.v[i]=get(sp+4+4*i);
    U p=get(sp+36);
    if(!glSpan(p,tex.v[7]))return 0;
    tex.pixels=address(p);
    checkedGL(138,(uint64_t)&tex,0,0,0,0);glCalls++;return 1;
  }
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
    int hdr=shooter==OR2 && !compressed && !sub && w==32 && h==32 &&
            ((args.v[6]==0x80e1 && args.v[7]==0x8367) ||
             (args.v[6]==0x84f9 && args.v[7]==0x84fa)) && p>=STACK && p-STACK<=sizeof stack-4096;
    // VF5 constructs all six faces of the environment map on the guest
    // stack. Validate the exact unpacked rows, including driver alignment.
    if((shooter==VF5 || shooter==VF5FS || shooter==VF5R) && p>=STACK && !compressed && !sub && w && h &&
       args.v[6]==0x1908 && !glInt(0x88ef) && !glInt(0xcf2) && !glInt(0xcf3) && !glInt(0xcf4)){
      U type=args.v[7],unit=type==0x1401?4:type==0x1406?16:type==0x140b?8:0;
      U align=glInt(0xcf5);
      if(!unit || !align || align>8 || (align&(align-1)))return 0;
      U row=w*unit,stride=(row+align-1)&~(align-1);
      hdr=glSpan(p,(h-1)*stride+row);
    }
    if (p && !hdr && (span > sizeof image || p - BASE > sizeof image - span)) {
      // ABC's depth-of-field filter builds an RGBA8 lookup row on the
      // i386 stack. One row has no inter-row padding. Check the whole row.
      if (compressed || sub || h != 1 || w == 0 || (args.v[6] != 0x1908 && args.v[6] != 0x1907) ||
          args.v[7] != 0x1401 || p - STACK > sizeof stack - w * (args.v[6]==0x1907?3:4))
        return 0;
    }
    args.ptr = p ? address(p) : 0;
    if (!boot.error)
      checkedGL(compressed ? 317
                : sub      ? 232
                           : 227,
                (uint64_t)&args, 0, 0, 0, 0);
    if(gunGame && !boot.error && args.v[0]==0xde1 && !args.v[1]){
      if(sub && p)rememberPatch(args.v,args.ptr);
      else if(!sub && boot.textureUpdates)forgetTexture(glInt(0x8069));
    }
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
                 {"glPointParameterfv",512,1},
                 {"glMaterialfv", 971, 2},
                 {"glLightModelfv", 949, 1},
                 {"glFogfv", 915, 1},
                 {"glNormal3fv", 983, 0},
                 {"glColor4fv", 882, 0},
                 {"glVertex4fv", 1105, 0},
                 {"glTexEnvfv", 1075, 2},
                 {"glVertexAttrib4fv", 289, 1},
                 {"glGetTexEnvfv",932,2},{"glGetTexEnviv",933,2},
                 {"glGetTexParameteriv",444,2},{"glGetTexParameterfv",441,2},
                 {"glGetQueryObjectiv",194,2},{"glGetProgramEnvParameterfvARB",1249,2},
                 {"glGetQueryObjectuiv",275,2},{"glGetProgramivARB",1253,2},
                 {"glUniform1fvARB",285,2},{"glUniform1ivARB",286,2},
                 {"glTexParameterfv", 229, 2},
                 {"glLoadTransposeMatrixf", 1128, 0},
                 {"glLoadMatrixf", 960, 0},
                 {"glMultMatrixd", 975, 0},
                 {"glGetMaterialfv", 926, 2},
                 {"glMultMatrixf", 976, 0},
                 {"glMultTransposeMatrixf", 1130, 0},
                 {"glSecondaryColor3fv",1173,0},
                 {"glColor3fv",866,0},{"glColor4fv",882,0},
                 {"glTexGenfv",1081,2},
                 {"glMultiTexCoord1fv",1134,1},{"glMultiTexCoord3fv",1150,1},
                 {"glMultiTexCoord4fv",1158,1},
                 {"glUniform2fvARB",242,2},{"glUniform3fvARB",248,2},
                 {"glUniform4fvARB",254,2},{"glUniformMatrix4fvARB",262,3},
                 {"glUniformMatrix3fvARB",261,3},{"glUniformMatrix2fvARB",260,3},
                 {"glColor4ubv", 888, 0},
                 {"glLightfv", 953, 2},
                 {"glVertex3fv", 1097, 0},
                 {"glTexCoord2fv", 1053, 0},
                 {"glMultiTexCoord2fv", 1142, 1},
                 {"glProgramEnvParameter4fvARB", 1262, 2},
                 {"glProgramLocalParameter4fvARB", 1266, 2},
                 {"glGetTexLevelParameteriv", 440, 3},
                 {"glLoadProgramNV",1320,3},{"glProgramStringARB", 1267, 3}};
  for (U i = 0; i < sizeof vectors / sizeof vectors[0]; i++)
    if (same(name, vectors[i].name)) {
      U count = vectors[i].argc, p = get(sp + 4 + 4 * count),
        span = (vectors[i].op == 1267 || vectors[i].op==1320) ? get(sp + 12) : 64;
      if(vectors[i].op==975)span=128;
      if(vectors[i].op==926)span=16;
      if(vectors[i].op==512)span=a==0x8129?12:4;
      if(vectors[i].op==285 || vectors[i].op==286){
        if(!b)return 1;
        if(b>16384)return 0;
        span=4*b;
      }
      if(vectors[i].op>=242 && vectors[i].op<=262){
        if(!b)return 1;
        if(b>16384)return 0;
        span=64*b;
      }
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
      if(shooter==VF5FS && vectors[i].op==1267 && a==0x8620){
        // Only use the automatic exposure sample when it is positive and
        // finite. Otherwise keep the scene exposure supplied by the game.
        const B *src=args.ptr,*end=src+span;
        const B *select=gsFind(src,end,"MOV ex_col.x (GT.w), tmp.x;");
        if(select && gsFind(src,select,"PARAM p_exposure = program.local[1];")){
          const B *next=gsFind(select,end,"MUL ex_col.y, ex_col.x, p_exposure.y;");
          static const B guard[]="MOVC _tmp0.x, tmp.x;\nMOV _tmp1.x, p_exposure.x;\nMOV _tmp1.x (GT.x), tmp.x;\n"
              "MOVC _tmp0.w, p_exposure.w;\nMOV ex_col.x (GT.w), _tmp1.x;\n";
          U size=0;
          if(!gsAppend(&size,src,select) || !gsAppend(&size,guard,guard+sizeof guard-1) ||
             !gsAppend(&size,next,end))return 0;
          args.ptr=gsProgram;args.values[2]=size;
        }
      }
      if(ghost && vectors[i].op==1267 && a==0x8620){
        U size=0;
        int rewritten=gsLighting(args.ptr,span,&size);
        if(rewritten<0)return 0;
        if(rewritten){
          if(gsFind(gsProgram,gsProgram+size,"BRA start"))return 0;
          args.ptr=gsProgram;args.values[2]=size;
          checkedGL(1267,(uint64_t)&args,0,0,0,0);
          boot.glArg=glInt(0x864b);
          if(boot.glArg!=~0u)return 0;
          glCalls++;return 1;
        }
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
  if((shooter==VF5FS || shooter==VF5R) && (same(name,"glGetCompressedTexImage") || same(name,"glGetTexImage"))){
    // Only tightly packed 2D readbacks to guest memory. Query the bound
    // mip level before handing the compatibility driver a destination.
    if(packId || glInt(0x88ed) || (a!=0xde1 && (a<0x8515 || a>0x851a)) ||
       b>15 || glInt(0xd02) || glInt(0xd03) || glInt(0xd04))return 0;
    U size=0;
    struct {U target,level,pname;U *out;} q={a,b,0x86a0,&size};
    if(same(name,"glGetCompressedTexImage")){
      U dst=get(sp+12);
      checkedGL(440,(uint64_t)&q,0,0,0,0);
      if(!size || !glSpan(dst,size))return 0;
      struct {U target,level;B *dst;} read={a,b,address(dst)};
      checkedGL(388,(uint64_t)&read,0,0,0,0);
    }else{
      U w=0,h=0,fmt=get(sp+12),type=get(sp+16),dst=get(sp+20);
      q.pname=0x1000;q.out=&w;checkedGL(440,(uint64_t)&q,0,0,0,0);
      q.pname=0x1001;q.out=&h;checkedGL(440,(uint64_t)&q,0,0,0,0);
      U align=glInt(0xd05);
      U channels=fmt==0x1908 || fmt==0x80e1?4:fmt==0x1907 || fmt==0x80e0?3:fmt==0x190a?2:fmt==0x1909?1:0;
      U width=type==0x1401?1:type==0x1406?4:type==0x140b?2:0;
      if(!channels || !width || !w || !h || w>16384 || h>16384 ||
         !(align==1 || align==2 || align==4 || align==8))return 0;
      U row=w*channels*width;
      uint64_t total=(uint64_t)((row+align-1)&~(align-1))*(h-1)+row;
      if(total>sizeof image || !glSpan(dst,(U)total))return 0;
      struct {U target,level,format,type;B *dst;} read={a,b,fmt,type,address(dst)};
      checkedGL(201,(uint64_t)&read,0,0,0,0);
    }
    glCalls++;return 1;
  }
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
  if((shooter==VF5 || shooter==VF5FS || shooter==VF5R) && same(name,"glBufferSubDataARB")){
    U len=get(sp+12),ptr=get(sp+16);
    if(!len)return 1;
    if(len>64*1024*1024 || !glSpan(ptr,len))return 0;
    struct {U target;uint64_t offset,size;B *data;} upload={a,b,len,address(ptr)};
    checkedGL(124,(uint64_t)&upload,0,0,0,0);glCalls++;return 1;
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
  // GSE streams vertices through a write-only ARB mapping. Keep the
  // mapping in guest memory so a state never contains a driver pointer.
  static U mapped, mappedSize;
  if(((a==0x8892 && (ghost || shooter==VF5R || shooter==VT3)) || (a==0x8893 && shooter==VT3)) && same(name,"glMapBufferARB")){
    if(mapped || b!=0x88b9)return 0;
    struct {U target, pname; U *value;} query={a,0x8764,&mappedSize};
    mappedSize=0;
    checkedGL(385,(uint64_t)&query,0,0,0,0);
    if(!mappedSize || mappedSize>64*1024*1024)return 0;
    *result=mapped=allocateBlock(mappedSize);
    return mapped!=0;
  }
  if(((a==0x8892 && (ghost || shooter==VF5R || shooter==VT3)) || (a==0x8893 && shooter==VT3)) && same(name,"glUnmapBufferARB")){
    if(!mapped)return 0;
    struct {U target; uint64_t offset,size; B *data;} upload={a,0,mappedSize,address(mapped)};
    checkedGL(124,(uint64_t)&upload,0,0,0,0);
    releaseBlock(mapped);
    mapped=0;
    *result=1;
    return 1;
  }
  // Accept offsets into buffer objects only, never raw client pointers.
  static U vertexBuffer, indexBuffer, arrayConfigured;
  // Stream interleaved guest vertices to a private VBO at draw time.
  static U streamVbo,clientBase,clientFormat,clientStride,clientSize;
  if(same(name,"glInterleavedArrays")){
    static const U sizes[]={8,12,12,16,24,24,40,20,32,24,32,32,48,60};
    if(a<0x2a20||a>0x2a2d||b>65536)return 0;
    clientSize=sizes[a-0x2a20];clientStride=b?b:clientSize;
    clientFormat=a;clientBase=get(sp+12);
    if(!vertexBuffer)return clientBase!=0;
    struct {U format,stride;uint64_t offset;} inter={a,b,clientBase};
    checkedGL(1119,(uint64_t)&inter,0,0,0,0);
    clientBase=0;arrayConfigured=1;return 1;
  }
  if(clientBase&&same(name,"glDrawArrays")){
    U count=get(sp+12);if(!count)return 1;
    if(b>1048576||count>1048576)return 0;
    uint64_t len=(uint64_t)(b+count-1)*clientStride+clientSize;
    if(len>sizeof image||!glSpan(clientBase,len))return 0;
    if(!streamVbo){
      struct {U count;U*p;} gen={1,&streamVbo};
      checkedGL(179,(uint64_t)&gen,0,0,0,0);if(!streamVbo)return 0;
    }
    U bind[]={0x8892,streamVbo};
    checkedGL(104,(uint64_t)bind,0,0,0,0);
    struct {U target;uint64_t size;B*data;U usage;} buf={0x8892,len,address(clientBase),0x88e0};
    checkedGL(121,(uint64_t)&buf,0,0,0,0);
    struct {U format,stride;uint64_t offset;} inter={clientFormat,clientStride,0};
    checkedGL(1119,(uint64_t)&inter,0,0,0,0);
    U draw[]={a,b,count};checkedGL(168,(uint64_t)draw,0,0,0,0);
    bind[1]=vertexBuffer;checkedGL(104,(uint64_t)bind,0,0,0,0);
    glCalls++;return 1;
  }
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
  if(same(name,"glClientActiveTexture")&&a>=0x84c0&&a<0x84c8)texUnit=a-0x84c0;
arraysAndDraw:
  ;
  // For client arrays hold only a guest offset and format until the draw.
  typedef struct {U base,vbo,op,step,width,unit;uint64_t layout[4];} Client;
  static Client arrays[29];
  static U captured[29];
  // SBXX draws overlays inside glPushClientAttrib / glPopClientAttrib.
  // Restore the emulated array state alongside the driver's saved pointers.
  if((shooter==VF5FS || shooter==VF5R) && !testBoot && (same(name,"glPushClientAttrib") || same(name,"glPopClientAttrib"))){
    typedef struct {
      U mask,unit,clients,ready,enabled,vertex,index,configured,base,format,stride,size;
      Client arrays[29];U captured[29];
    } Snapshot;
    static Snapshot stackGL[16];
    static U depth;
    if(same(name,"glPushClientAttrib")){
      if(depth==16)return 0;
      Snapshot *s=stackGL+depth++;
      s->mask=a;
      if(a&2){
        s->unit=texUnit;s->clients=ghostClients;s->ready=ghostReady;s->enabled=ghostEnabled;
        s->vertex=vertexBuffer;s->index=indexBuffer;s->configured=arrayConfigured;
        s->base=clientBase;s->format=clientFormat;s->stride=clientStride;s->size=clientSize;
        memcpy(s->arrays,arrays,sizeof arrays);memcpy(s->captured,captured,sizeof captured);
      }
      checkedGL(1123,(uint64_t)&a,0,0,0,0);
    }else{
      if(!depth)return 0;
      Snapshot *s=stackGL+--depth;
      checkedGL(1121,0,0,0,0,0);
      if(s->mask&2){
        texUnit=s->unit;ghostClients=s->clients;ghostReady=s->ready;ghostEnabled=s->enabled;
        vertexBuffer=s->vertex;indexBuffer=s->index;arrayConfigured=s->configured;
        clientBase=s->base;clientFormat=s->format;clientStride=s->stride;clientSize=s->size;
        for(U i=0;i<29;i++)s->arrays[i].vbo=arrays[i].vbo;
        memcpy(arrays,s->arrays,sizeof arrays);memcpy(captured,s->captured,sizeof captured);
      }
    }
    glCalls++;return 1;
  }
  if(gunGame && pointerOp && pointerOp!=170){
    if(pointerOp==266&&a>=16)return 0;
    U id=pointerOp==1125?0:pointerOp==1120?1:pointerOp==1112?2:pointerOp==1184?3:
         pointerOp==1163?4:pointerOp==1124?5+texUnit:13+a;
    Client *t=arrays+id;t->base=0;
    if(MIXED_ARRAYS){
      captured[id]=vertexBuffer;
      if(vertexBuffer)ghostReady|=1u<<id;
      else ghostReady&=~(1u<<id);
    }
    if(!vertexBuffer){
      U n=pointerOp==266?5:(pointerOp==1120||pointerOp==1163)?2:3;
      U p=get(sp+4+4*n);
      if(!p)return 1;
      U components=n==2?(pointerOp==1120?3:1):n==5?b:a;
      U type=n==2?a:n==5?get(sp+12):b;
      U size=type==0x140a?8:type==0x1406||type==0x1405||type==0x1404?4:
             type==0x1403||type==0x1402?2:type==0x1400||type==0x1401?1:0;
      U stride=get(sp+4*n);
      if(!size||!components||components>4||stride>65536||!glSpan(p,components*size))return 0;
      t->base=p;t->width=components*size;t->step=stride?stride:t->width;t->op=pointerOp;t->unit=texUnit;
      for(U i=0;i<n;i++)((U*)t->layout)[i]=get(sp+4+i*4);
      if(MIXED_ARRAYS)ghostReady|=1u<<id;
      if(id==0||id==13){clientBase=0;arrayConfigured=1;}
      return 1;
    }
  }
  // GSE mixes VBO-backed attributes and client data. Use a bounded copy
  // of its element stream both for sizing client arrays and for the draw.
  static U indices[65536];
  if(gunGame && (pointerOp==170||same(name,"glDrawArrays"))){
    U high=0;
    if(!pointerOp){
      U count=get(sp+12);if(!count)return 1;
      if(b>1048576||count>1048576)return 0;
      high=b+count-1;
    }else if(!indexBuffer){
      U type=get(sp+12),size=type==0x1403?2:type==0x1405?4:type==0x1401?1:0;
      U src=get(sp+16);if(!b)return 1;
      if(!size||b>1048576||!glSpan(src,b*size))return 0;
      for(U i=0;i<b;i++){
        U v=get(src+i*size)&(size==1?255:size==2?65535:~0u);if(v>high)high=v;
      }
    }
    if(pointerOp && indexBuffer && MIXED_ARRAYS){
      U type=get(sp+12),width=type==0x1403?2:type==0x1405?4:type==0x1401?1:0;
      U offset=get(sp+16),capacity=0;
      if(!b)return 1;
      if(!width || b>sizeof indices/width)return 0;
      struct {U target,pname;U *value;} query={0x8893,0x8764,&capacity};
      checkedGL(385,(uint64_t)&query,0,0,0,0);
      if(offset>capacity || b*width>capacity-offset){
        boot.glArg=capacity;boot.glRet=indexBuffer;return 0;
      }
      struct {U target;uint64_t offset,size;U *dst;} read={0x8893,offset,b*width,indices};
      checkedGL(387,(uint64_t)&read,0,0,0,0);
      for(U j=0;j<b;j++){
        U value=width==4?indices[j]:width==2?((uint16_t*)indices)[j]:((B*)indices)[j];
        if(value>high)high=value;
      }
    }
    for(U i=0;i<29;i++){
      Client*t=arrays+i;if(!t->base)continue;
      if(MIXED_ARRAYS && !(ghostClients&(1u<<i)))continue;
      if(pointerOp&&indexBuffer&&!MIXED_ARRAYS)return 0;
      uint64_t len=(uint64_t)high*t->step+t->width;
      if(len>sizeof image||!glSpan(t->base,len))return 0;
      if(!t->vbo){
        struct {U count;U*p;} gen={1,&t->vbo};
        checkedGL(179,(uint64_t)&gen,0,0,0,0);if(!t->vbo)return 0;
      }
      U bind[]={0x8892,t->vbo};checkedGL(104,(uint64_t)bind,0,0,0,0);
      struct {U target;uint64_t size;B*data;U usage;} data={0x8892,len,address(t->base),0x88e0};
      checkedGL(121,(uint64_t)&data,0,0,0,0);
      U unit=0x84c0+t->unit;
      if(t->op==1124)checkedGL(1126,(uint64_t)&unit,0,0,0,0);
      checkedGL(t->op,(uint64_t)t->layout,0,0,0,0);
      unit=0x84c0+texUnit;
      if(t->op==1124)checkedGL(1126,(uint64_t)&unit,0,0,0,0);
      bind[1]=vertexBuffer;checkedGL(104,(uint64_t)bind,0,0,0,0);
    }
    if(MIXED_ARRAYS)syncGhostArrays();
  }
  if (pointerOp) {
    U count = pointerOp == 266 ? 5 : (pointerOp == 1120 || pointerOp == 1163) ? 2 : 3;
    U offset = get(sp + 4 + count * 4);
    if(shooter==VT3 && pointerOp==170 && indexBuffer && (ghostEnabled&8192)){
      U pos=0,uv=8;
      for(U key=9;key<=10;key++)if(ghostEnabled&(1u<<(13+key)))gpu(173,(uint64_t)&key,0,0,0,0);
      gpu(173,(uint64_t)&pos,0,0,0,0);
      if(ghostEnabled&(1u<<21))gpu(173,(uint64_t)&uv,0,0,0,0);
      struct {U mode,n,type;uint64_t offset;} draw={a,b,get(sp+12),offset};
      checkedGL(170,(uint64_t)&draw,0,0,0,0);
      glCalls++;return 1;
    }
    if(MIXED_ARRAYS && pointerOp==170 && indexBuffer){
      U bind[]={0x8893,0};
      checkedGL(104,(uint64_t)bind,0,0,0,0);
      struct {U mode,n,type;U *data;} draw={a,b,get(sp+12),indices};
      checkedGL(170,(uint64_t)&draw,0,0,0,0);
      bind[1]=indexBuffer;
      checkedGL(104,(uint64_t)bind,0,0,0,0);
      glCalls++;return 1;
    }
    if(pointerOp==170 && !indexBuffer){
      U type=get(sp+12),size=type==0x1403?2:type==0x1405?4:type==0x1401?1:0;
      if(!size||!b||b>1048576||!glSpan(offset,b*size))return 0;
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
    if (pointerOp == 1125 || (pointerOp == 266 && a == 0)){
      clientBase=0;arrayConfigured = 1;
    }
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
  if (!gunGame && (code==267 || code==221) && activeFbo==screen && get(sp+12)==1024 && get(sp+16)==1024) {
    ((U*)block)[2]=VIDEO_W; ((U*)block)[3]=VIDEO_H;
  }
  if(code==267||code==221){
    RectState *rs=rects+drawable;
    memcpy(code==267?rs->viewport:rs->scissor,block,16);
  }
  if((code==172||code==165)&&a==0xc11)rects[drawable].test=code==172;
  // A GLX window does not expose its attachments. Detaching textures from
  // guest framebuffer zero must never detach Chimera's color/depth storage.
  if((shooter==LGJ || shooter==LGJSP) && activeFbo==defaultTarget() &&
     (code==177 || code==178))return 1;
  if (code == 109) {
    activeFbo = b ? b : defaultTarget();
    ((U *)block)[1] = activeFbo;
  }
  // GL_NONE is valid for the depth-only passes in Rambo.
  if(same(name,"glDrawBuffer")){
    code=352;
    ((U*)block)[0]=a;
  }
  if ((code == 216 || code == 352) && activeFbo == defaultTarget() &&
      (a == 0x404 || a == 0x405)) {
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
      if (same(name, "glGenQueries"))code=183;
      if (same(name, "glDeleteQueries"))code=155;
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
    if(MIXED_ARRAYS && code==152){
      // Deleting a bound buffer resets that binding in OpenGL, including
      // references captured by pointers on the current vertex array.
      for(U j=0;j<a;j++){
        U id=get(b+4*j);if(!id)continue;
        if(vertexBuffer==id)vertexBuffer=0;
        if(indexBuffer==id)indexBuffer=0;
        for(U i=0;i<29;i++)if(captured[i]==id){
          captured[i]=0;
          ghostReady&=~(1u<<i);
        }
      }
      syncGhostArrays();
    }
    if(gunGame && code==160 && boot.textureUpdates)
      for(U i=0;i<a;i++)forgetTexture(get(b+4*i));
    if (code == 190 && a == 0x8ca6 && get(b) == defaultTarget())
      put(b, 0);
  } else if (!boot.error)
    *result = checkedGL(code, (uint64_t)block, 0, 0, 0, 0);
  glCalls++;
  return 1;
}
