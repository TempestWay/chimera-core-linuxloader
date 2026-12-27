// Virtual OpenAL queues for the Lindbergh Red audio libraries.
// Buffer contents and all resampling cursors belong to the Chimera state.
typedef struct {U used,p,capacity,frames,rate,width,channels;} GsBuffer;
typedef struct {U used,state,count,done,offset,phase,queue[128];} GsSource;
static GsBuffer gsBuffers[2049];
static GsSource gsSources[129];

static int gsAL(const char *name,U *result){
  U a=boot.args[0],b=boot.args[1],n=boot.args[2];
#define AL(x) same(name,x)
  if(AL("alGenSources")||AL("alGenBuffers")||AL("alDeleteSources")||AL("alDeleteBuffers")){
    int source=AL("alGenSources")||AL("alDeleteSources");
    int create=AL("alGenSources")||AL("alGenBuffers");
    U limit=source?128:2048;
    if(a>limit || (a && !glSpan(b,4*a)))return 0;
    for(U i=0;i<a;i++){
      U id=1;
      if(create){
        while(id<=limit && (source?gsSources[id].used:gsBuffers[id].used))id++;
        if(id>limit)return 0;
        put(b+i*4,id);
        if(source)gsSources[id]=(GsSource){1,0x1011};
        else gsBuffers[id].used=1;
      }else{
        id=get(b+i*4);if(!id || id>limit)continue;
        if(source)gsSources[id].used=0;
        else{releaseBlock(gsBuffers[id].p);gsBuffers[id]=(GsBuffer){0};}
      }
    }
    return 1;
  }
  if(AL("alIsSource")){*result=a<=128 && gsSources[a].used;return 1;}
  if(AL("alIsBuffer")){*result=a<=2048 && gsBuffers[a].used;return 1;}
  if(AL("alBufferData")){
    U size=boot.args[3],rate=boot.args[4];
    if(a>2048||!gsBuffers[a].used||b<0x1100||b>0x1103||
       !glSpan(n,size)||size>4194304||!rate||rate>192000)return 0;
    GsBuffer *buf=gsBuffers+a;
    if(buf->capacity<size){
      releaseBlock(buf->p);buf->p=allocateBlock(size);
      if(!buf->p)return 0;
      buf->capacity=size;
    }
    buf->channels=1+((b>>1)&1);buf->width=1+(b&1);buf->rate=rate;
    buf->frames=size/(buf->channels*buf->width);
    if(size)memcpy(address(buf->p),address(n),size);
    return 1;
  }
  if(AL("alSourcePlayv")){
    if(a>128 || (a && !glSpan(b,4*a)))return 0;
    for(U i=0;i<a;i++){
      U id=get(b+4*i);if(id<=128)gsSources[id].state=0x1012;
    }
    return 1;
  }
  if(a>128 || !gsSources[a].used)return 0;
  GsSource *s=gsSources+a;
  if(AL("alGetSourcei")){
    put(n,b==0x1010?s->state:b==0x1015?s->count:b==0x1016?s->done:
          b==0x1025?s->offset:0);
  }else if(AL("alSourcePlay"))s->state=0x1012;
  else if(AL("alSourceStop")){
    s->state=0x1014;s->done=s->count;s->offset=s->phase=0;
  }else if(AL("alSourcePause"))s->state=0x1013;
  else if(AL("alSourcei")){
    if(b==0x1009 && !n)s->count=s->done=s->offset=s->phase=0;
  }else if(AL("alSourceQueueBuffers")){
    if(b>128-s->count || (b && !glSpan(n,4*b)))return 0;
    for(U i=0;i<b;i++){
      U id=get(n+i*4);if(id>2048 || !gsBuffers[id].used)return 0;
      s->queue[s->count++]=id;
    }
  }else if(AL("alSourceUnqueueBuffers")){
    if(b>s->done || (b && !glSpan(n,4*b)))return 0;
    for(U i=0;i<b;i++)put(n+i*4,s->queue[i]);
    s->count-=b;s->done-=b;
    for(U i=0;i<s->count;i++)s->queue[i]=s->queue[b+i];
  }else return 0;
  return 1;
#undef AL
}
static void gsMix(int *mix){
  for(U id=1;id<=128;id++){
    GsSource *s=gsSources+id;
    if(!s->used||s->state!=0x1012)continue;
    for(U t=0;t<800;){
      if(s->done==s->count){s->state=0x1014;break;}
      GsBuffer *buf=gsBuffers+s->queue[s->done];
      if(s->offset>=buf->frames){s->offset-=buf->frames;s->done++;continue;}
      const B *p=address(buf->p+s->offset*buf->channels*buf->width);
      for(U c=0;c<2;c++){
        int sample=buf->width==2?(int16_t)(p[0]|p[1]<<8):((int)*p-128)*256;
        mix[2*t+c]+=sample;
        if(buf->channels==2)p+=buf->width;
      }
      s->phase+=buf->rate;s->offset+=s->phase/48000;s->phase%=48000;
      t++;
    }
  }
}
