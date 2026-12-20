/* Silent buffers timed by the virtual frame clock. Offsets are bytes. */
typedef struct { U size,user,rate,channels,pos,start,mode,loop,end; } Voice;
static Voice voices[128];
static int sound(const char *name,U *result) {
 U a=boot.args[0],b=boot.args[1];
 if(same(name,"SEGAAPI_CreateBuffer")){
  U i=0;while(i<128&&voices[i].size)i++;
  U size=get(a+24);
  if(!size||i==128||size>sizeof image||heap-BASE>sizeof image-size-32)return 0;
  Voice *v=voices+i;
  v->size=v->end=size;v->rate=get(a+4);v->channels=get(a+12);v->user=get(a+20);
  v->pos=v->mode=v->loop=0;
  if(!boot.args[2]||!get(a+32)){
   heap=(heap+15)&~15u;put(a+32,heap);heap+=size;
  }
  put(a+28,0);put(boot.args[3],i+1);return 1;
 }
 if(!a||a>128||!voices[a-1].size)return 0;
 Voice *v=voices+a-1;
 if(v->mode==1){
  uint64_t pos=v->pos+(uint64_t)(boot.frames-v->start)*v->rate*v->channels*2/60;
  if(pos>=v->end&&v->loop)pos%=v->end;
  if(pos>=v->end){pos=v->end;v->mode=0;}
  v->pos=pos;v->start=boot.frames;
 }
 if(same(name,"SEGAAPI_Play")){v->mode=1;v->start=boot.frames;}
 else if(same(name,"SEGAAPI_Stop")){v->pos=v->mode=0;}
 else if(same(name,"SEGAAPI_Pause"))v->mode=2;
 else if(same(name,"SEGAAPI_GetPlaybackStatus"))*result=v->mode;
 else if(same(name,"SEGAAPI_GetPlaybackPosition"))*result=v->pos;
 else if(same(name,"SEGAAPI_SetPlaybackPosition"))v->pos=b;
 else if(same(name,"SEGAAPI_SetEndOffset"))v->end=b&&b<v->size?b:v->size;
 else if(same(name,"SEGAAPI_SetLoopState"))v->loop=b;
 else if(same(name,"SEGAAPI_SetSampleRate"))v->rate=b;
 else if(same(name,"SEGAAPI_SetUserData"))v->user=b;
 else if(same(name,"SEGAAPI_GetUserData"))*result=v->user;
 else if(same(name,"SEGAAPI_DestroyBuffer"))v->size=0;
 else return 0;
 return 1;
}
