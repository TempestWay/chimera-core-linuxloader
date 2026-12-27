// The game fills PCM buffers in guest RAM. All cursors, including the
// fractional sample position, are part of the normal Chimera state.
typedef struct {
 U size,user,rate,channels,pos,mode,loop,end,data,width,phase,first,last,owned;
 U volume[2],dest[2][8],level[2][8],routed[2];
} Voice;
static Voice voices[128];
static void mixFrame(void){
 int mix[1600]={0},stereo=0;
 for(U i=0;i<128;i++){
  Voice *v=voices+i;
  if(!v->size||v->mode!=1)continue;
  int audible=0;
  U stride=v->width*v->channels;
  if(!stride||v->channels>2||v->rate>384000||v->data-BASE>sizeof image-v->size)continue;
  U end=v->loop&&v->last&&v->last<v->end?v->last:v->end;
  U first=v->first<end?v->first:0;
  if(end-first<stride)continue;
  int gain[2][2]={{0}};
  for(U c=0;c<v->channels;c++){
   if(!v->routed[c]){
    gain[c][c]=65535;
    if(v->channels==1)gain[c][1]=65535;
   }else for(U j=0;j<8;j++){
    U dest=v->dest[c][j],level=v->level[c][j]>>16;
    if(dest<2)gain[c][dest]+=level;
    else if(dest==2||dest==3){gain[c][0]+=level/2; gain[c][1]+=level/2;}
    else if(dest==4||dest==5)gain[c][dest-4]+=level/2;
   }
   for(int k=0;k<2;k++)
    gain[c][k]=((uint64_t)gain[c][k]*(v->volume[c]>>16))>>16;
  }
  for(U t=0;t<800;t++){
   if(v->pos>end-stride){
    if(!v->loop){v->pos=end;v->mode=0;break;}
    v->pos=first+(v->pos>=end?(v->pos-end)%(end-first):0);
    if(v->pos>end-stride)v->pos=first;
   }
   const B *src=image+(v->data-BASE)+v->pos;
   for(U c=0;c<v->channels;c++,src+=v->width){
    int x=v->width==2?(int16_t)(src[0]|src[1]<<8):((int)src[0]-128)*256;
    if(v->channels==1 && x){boot.mono[0]++;if(gain[c][0]||gain[c][1])boot.mono[1]++;if(v->rate==44100)boot.mono[2]++;}
    if(v->channels==2 && x && (gain[c][0]||gain[c][1]))audible=1;
    for(int k=0;k<2;k++)mix[2*t+k]+=((int64_t)x*gain[c][k])>>16;
   }
   v->phase+=v->rate;
   v->pos+=stride*(v->phase/48000);
   v->phase%=48000;
  }
  stereo+=audible;
 }
 U peak=0;
 for(int i=0;i<1600;i++){
  int x=mix[i]/4; // leave headroom for concurrent BGM, speech and effects
  if(x>32767||x< -32768)boot.clipSamples++;
  audioOut[i]=x>32767?32767:x< -32768?-32768:x;
  U magnitude=audioOut[i]<0?-audioOut[i]:audioOut[i];
  if(magnitude>peak)peak=magnitude;
 }
 if(stereo)boot.stereoFrames++;
 if(stereo>1)boot.simultaneousStreams++;
 if(peak)boot.audioFrames++;
 if(peak>boot.audioPeak)boot.audioPeak=peak;
}
static int sound(const char *name,U *result) {
 U a=boot.args[0],b=boot.args[1];
 if(same(name,"SEGAAPI_CreateBuffer")){
  U i=0;while(i<128&&voices[i].size)i++;
  U size=get(a+24);
  if(!size||i==128||size>sizeof image-32)return 0;
  Voice *v=voices+i;
  memset(v,0,sizeof *v);
  v->width=get(a+8)==4?1:2;
  v->volume[0]=v->volume[1]=~0u;
  v->dest[0][1]=v->dest[1][1]=1;
  v->size=v->end=size;v->rate=get(a+4);v->channels=get(a+12);v->user=get(a+20);
  v->pos=v->mode=v->loop=0;
  if(!boot.args[2]||!get(a+32)){
   v->owned=1;put(a+32,allocateBlock(size));
  }
  v->data=get(a+32);
  put(a+28,0);put(boot.args[3],i+1);return 1;
 }
 if(!a||a>128||!voices[a-1].size)return 0;
 Voice *v=voices+a-1;
 if(same(name,"SEGAAPI_Play")){if(v->channels<3)boot.playCount[v->channels]++;v->mode=1;}
 else if(same(name,"SEGAAPI_SetChannelVolume")&&b<2)v->volume[b]=boot.args[2];
 else if(same(name,"SEGAAPI_SetSendRouting")&&b<2&&boot.args[2]<8)v->dest[b][boot.args[2]]=boot.args[3];
 else if(same(name,"SEGAAPI_SetSendLevel")&&b<2&&boot.args[2]<8){
  v->level[b][boot.args[2]]=boot.args[3];v->routed[b]=1;
 }
 else if(same(name,"SEGAAPI_SetStartLoopOffset"))v->first=b;
 else if(same(name,"SEGAAPI_SetEndLoopOffset"))v->last=b;
 else if(same(name,"SEGAAPI_Stop")){v->phase=v->pos=v->mode=0;}
 else if(same(name,"SEGAAPI_Pause"))v->mode=2;
 else if(same(name,"SEGAAPI_GetPlaybackStatus"))*result=v->mode;
 else if(same(name,"SEGAAPI_GetPlaybackPosition"))*result=v->pos;
 else if(same(name,"SEGAAPI_SetPlaybackPosition")){v->pos=b;v->phase=0;}
 else if(same(name,"SEGAAPI_SetEndOffset"))v->end=b&&b<v->size?b:v->size;
 else if(same(name,"SEGAAPI_SetLoopState"))v->loop=b;
 else if(same(name,"SEGAAPI_SetSampleRate"))v->rate=b;
 else if(same(name,"SEGAAPI_SetUserData"))v->user=b;
 else if(same(name,"SEGAAPI_GetUserData"))*result=v->user;
 else if(same(name,"SEGAAPI_DestroyBuffer")){if(v->owned)releaseBlock(v->data);v->size=0;}
 else return 0;
 return 1;
}
