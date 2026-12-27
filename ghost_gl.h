// The four GSE unit lighting programs walk an eight-element light table.
// Emit forward-only control flow for NV_vertex_program2. Keep the original
// per-light math, light ordering and accumulator registers.
static const B *gsFind(const B *s,const B *end,const char *key){
  for(;s<end;s++){
    U i=0;
    while(key[i] && i<(U)(end-s) && s[i]==(B)key[i])i++;
    if(!key[i])return s;
  }
  return 0;
}
static B gsProgram[98304];
static int gsAppend(U *pos,const B *from,const B *to){
  if(!from || !to || to<from || to-from>sizeof gsProgram-*pos)return 0;
  memcpy(gsProgram+*pos,from,to-from);*pos+=to-from;return 1;
}
static int gsLighting(const B *src,U size,U *len){
  const B *end=src+size;
  if(!gsFind(src,end,"BRA startpoint"))return 0;
  const char *starts[]={"startpoint:","startspot:","startdirectional:"};
  const char *ends[]={"endpoint:","endspot:","enddirectional:"};
  const char *subs[]={"pointLight:","spotLight:","directionalLight:"};
  const char *branches[]={"BRA endpoint (LE.x);","BRA endspot (LE.x);","BRA enddirectional (LE.x);"};
  const B *cursor=src;
  *len=0;
#define APPEND(x,y) do{if(!gsAppend(len,x,y))return -1;}while(0)
#define LINE(x) APPEND((const B*)(x),(const B*)(x)+sizeof(x)-1)
  for(U i=0;i<3;i++){
    const B *start=gsFind(cursor,end,starts[i]);
    const B *stop=start?gsFind(start,end,ends[i]):0;
    const B *body=stop?gsFind(stop,end,subs[i]):0;
    const B *ret=body?gsFind(body,end,"RET;"):0;
    const B *exit=start?gsFind(cursor,start,branches[i]):0;
    if(!exit||!stop||!body||!ret)return -1;
    while(*body!=':')body++;
    APPEND(cursor,start);
    if(!i){LINE("# GSE bounded lighting\n");}
    for(U j=0;j<8;j++){
      LINE("ARL addrIndex.x, index.y;\nMOV index.z, lightIndexArray[addrIndex.x].x;\nARL addrParam.x, index.z;\n");
      APPEND(body+1,ret);
      LINE("\nADD index.y, index.y, 1.0;\nSUBC index.x, index.x, 1.0;\n");
      if(j!=7)APPEND(exit,start);
    }
    cursor=stop;
  }
  const B *jump=gsFind(cursor,end,"BRA final;");
  const B *final=jump?gsFind(jump,end,"final:"):0;
  if(!final)return -1;
  APPEND(cursor,jump);
  APPEND(final+6,end);
#undef LINE
#undef APPEND
  return 1;
}
