// Guest libstdc++ input streams. Data stays in the emulated heap.
typedef struct {U self,ios,data,size,pos;} InputStream;
enum { STREAM_COUNT=128 };
static InputStream streams[STREAM_COUNT];
static int vfStringBuffer(U a,U b){
    put(a+44,b);
    U p=get(a+80),end=p+strsize(a+80);
    if(b&8){
      U i=0;while(i<STREAM_COUNT && streams[i].self && streams[i].self!=a-8)i++;
      if(i==STREAM_COUNT || end<p || !glSpan(p,end-p+1)){
        boot.glArg=i;boot.glRet=p;return 0;
      }
      streams[i]=(InputStream){a-8,a+84,p,end-p,0};
    }
    put(a+16,p);put(a+20,p);put(a+24,end);
    put(a+28,p);put(a+32,p);put(a+36,end);
    return 1;
}
static int streamIO(const char *name,U *result){
  U a=boot.args[0],b=boot.args[1],n=boot.args[2];
  if((shooter==VF5FS || shooter==VF5R) && prefix(name,"_ZNSt15basic_streambufIcSt11char_traitsIcEE")){
    if(same(name,"_ZNSt15basic_streambufIcSt11char_traitsIcEEC2Ev")){
      put(a,shooter==VF5R?0x89a7030:0x8bb2760);
      for(U i=4;i<32;i+=4)put(a+i,0);
      *result=a;return 1;
    }
    int writing=same(name,"_ZNSt15basic_streambufIcSt11char_traitsIcEE6xsputnEPKci");
    if(writing || same(name,"_ZNSt15basic_streambufIcSt11char_traitsIcEE6xsgetnEPci")){
      U slot=a+(writing?20:8),p=get(slot),end=get(slot+4);
      if(end<p || (int)n<0)return 0;
      U count=n<end-p?n:end-p;
      if(count){
        if(!glSpan(b,count)||!glSpan(p,count))return 0;
        memcpy(address(writing?p:b),address(writing?b:p),count);
        put(slot,p+count);
      }
      *result=count;return 1;
    }
    if(same(name,"_ZNSt15basic_streambufIcSt11char_traitsIcEE5uflowEv")){
      U p=get(a+8);*result=~0u;
      if(p<get(a+12)){*result=*address(p);put(a+8,p+1);}
      return 1;
    }
    if(same(name,"_ZNSt15basic_streambufIcSt11char_traitsIcEE9showmanycEv") ||
       same(name,"_ZNSt15basic_streambufIcSt11char_traitsIcEE4syncEv") ||
       same(name,"_ZNSt15basic_streambufIcSt11char_traitsIcEE5imbueERKSt6locale")){
      *result=0;return 1;
    }
  }
  if(same(name,"_ZNSt8ios_baseC2Ev")||prefix(name,"_ZNSt9basic_iosIcSt11char_traitsIcEE4init")){
    if(shooter==VF5){
      put(0x85f7ba0,88);put(0x85f7754,0x85f7bac);put(0x85f7758,0x85f7bc0);
      put(0x85f77c0,144);put(0x85f7974,0x85f77cc);put(0x85f7978,0x85f77e0);
      put(0x85f7798,92);
      put(0x85f7c2c,0x85f77a4);put(0x85f7c30,0x85f77b8);
    }
    if(shooter==VF5R){
      // basic_ostringstream: virtual basic_ios at +44.
      put(0x89a6d78,44);
      put(0x89a6fdc,0x89a6d84);put(0x89a6fe0,0x89a6d98);
    }
    if(shooter==VT3 && testBoot){
      put(0x820add0,92);put(0x820aeec,0x820addc);put(0x820aef0,0x820adf0);
    }
    if(shooter==VT3 && !testBoot){
      // vt3_Lindbergh inlines the i386 ifstream constructor using its VTT.
      put(0x84e7978,144);put(0x84e7950,92);
      put(0x84e7ad4,0x84e795c);put(0x84e7ad8,0x84e7970);
      put(0x84e7a34,0x84e7984);put(0x84e7a38,0x84e7998);
    }
    if(shooter==VF5FS || shooter==VF5R){
      put(a+12,0x1002);
      if(prefix(name,"_ZNSt9basic_ios"))put(a+120,b);
    }
    put(a+20,0);return 1;
  }
  if((shooter==VF5 || shooter==VF5FS || shooter==VF5R) && same(name,"_ZNSt8ios_baseD2Ev")){
    for(U i=0;i<STREAM_COUNT;i++)if(streams[i].ios==a)streams[i]=(InputStream){0};
    return 1;
  }
  if(same(name,"_ZNSt8ios_baseD2Ev")||same(name,"_ZNSt6localeD1Ev")||
     same(name,"_ZNSt12__basic_fileIcED1Ev")||same(name,"_ZNSiD1Ev")||
     same(name,"_ZNSt13basic_filebufIcSt11char_traitsIcEEC1Ev"))return 1;
  if(prefix(name,"_ZNSt9basic_iosIcSt11char_traitsIcEE5clear")){
    put(a+20,b);return 1;
  }
  if(prefix(name,"_ZNKSt9basic_iosIcSt11char_traitsIcEE5widen")){
    *result=b&255;return 1;
  }
  // VF5 uses the older GLIBCPP layout: a string at stringbuf+80.
  if((shooter==VF5 || shooter==VT3) && prefix(name,"_ZNSt15basic_stringbufIcSt11char_traitsIcESaIcEE17_M_stringbuf_init")){
    return vfStringBuffer(a,b);
  }
  if(shooter==VF5 && same(name,"_ZNKSt15basic_stringbufIcSt11char_traitsIcESaIcEE3strEv")){
    assign(a,get(b+80),strsize(b+80),0);*result=a;return 1;
  }
  // i386 basic_iostream has an ostream subobject at +8 and stringbuf at +12.
  if(shooter==VF5R && prefix(name,"_ZNSt18basic_stringstreamIcSt11char_traitsIcESaIcEEC1")){
    put(0x89a6fe8,52);put(0x89a6ffc,44);
    for(U i=0;i<10;i++)put(0x89a6ee8+4*i,i==4?0x89a7008:0x89a6ff4);
    put(a,0x89a6ff4);put(a+4,0);put(a+8,0x89a7008);put(a+12,0x89a6e80);
    for(U i=16;i<44;i+=4)put(a+i,0);
    put(a+44,b);assign(a+48,0,0,0);
    put(a+52,0x89a701c);put(a+64,0x1002);put(a+72,0);put(a+172,a+12);
    *result=a;return 1;
  }
  if(rambo && prefix(name,"_ZNSt18basic_stringstream")){
    if(prefix(name,"_ZNSt18basic_stringstreamIcSt11char_traitsIcESaIcEEC1")){
      // Inline base destructors use the VTT copy relocations in ramboM.
      U vtt=0x8427ab0,table=0x8427b80;
      for(U i=0;i<10;i++){
        U v=table+12+(i==4?16:0);
        put(vtt+i*4,v);put(v-12,i==4?44:52);
      }
      put(a,get(vtt));put(a+8,get(vtt+16));
      for(U i=12;i<=52;i+=4)put(a+i,0);
      put(a+44,b);assign(a+48,0,0,0);
    }
    return 1;
  }
  if(shooter==VF5FS || shooter==VF5R){
    // i386 ostringstream: streambuf at +4, string at +40, ios at +44.
    if(prefix(name,"_ZNSt19basic_ostringstreamIcSt11char_traitsIcESaIcEEC1")){
      put(a,shooter==VF5R?0x89a6d84:0x8bb2504);put(a+44,shooter==VF5R?0x89a6d98:0x8bb2518);put(a+64,0);
      put(a+4,shooter==VF5R?0x89a6e80:0x8bb2618);
      for(U i=8;i<36;i+=4)put(a+i,0);
      put(a+36,b|16);assign(a+40,0,0,0);*result=a;return 1;
    }
    if(prefix(name,"_ZNSt19basic_ostringstreamIcSt11char_traitsIcESaIcEED1")||same(name,"_ZNSoD1Ev"))return 1;
    if(same(name,"_ZNKSt19basic_ostringstreamIcSt11char_traitsIcESaIcEE3strEv")){
      assign(a,get(b+40),strsize(b+40),0);*result=a;return 1;
    }
  }
  int writeBytes=(shooter==VF5FS || shooter==VF5R) && same(name,"_ZNSo5writeEPKci");
  int writeChar=(shooter==VF5FS || shooter==VF5R) && (same(name,"_ZNSo3putEc") ||
      (prefix(name,"_ZStlsISt") && !same(name,"_ZStlsISt11char_traitsIcEERSt13basic_ostreamIcT_ES5_PKc")));
  if(writeBytes||writeChar||prefix(name,"_ZSt4endl")||prefix(name,"_ZStls")||prefix(name,"_ZNSolsE")){
    if((shooter==VF5FS && get(a)==0x88ccacc) || (shooter==VF5R && get(a+4)==0x8764f28)){
      // prj::ostrstream has an inline, fixed-capacity buffer. The game
      // reserves one extra byte for str() to append its terminator.
      U p=get(a+24),end=get(a+28),src=b,len=0;
      if(end<p)return 0;
      if(writeBytes)len=n;
      else if(writeChar || prefix(name,"_ZSt4endl")){
        src=CAB_SYS+0x6000;*address(src)=writeChar?b:10;len=1;
      }else if(prefix(name,"_ZNSolsE")){
        U v=b,flags=get(a+52),base=flags&8?16:flags&64?8:10;
        int neg=same(name,"_ZNSolsEl") && base==10 && (int)v<0;
        if(neg)v=0-v;
        src=CAB_SYS+0x6020;
        do{
          U digit=v%base;
          *address(--src)=digit<10?'0'+digit:((flags&0x4000)?'A':'a')+digit-10;
          v/=base;
        }while(v);
        if(neg)*address(--src)='-';
        len=CAB_SYS+0x6020-src;
      }else if(prefix(name,"_ZStlsIc")){src=get(b);len=strsize(b);}
      else len=length(b);
      if(len>end-p){put(a+60,get(a+60)|1);len=end-p;}
      if(len){
        if(!glSpan(src,len)||!glSpan(p,len))return 0;
        memcpy(address(p),address(src),len);put(a+24,p+len);
      }
      *result=a;return 1;
    }
    U obj=a+(shooter==VF5?84:40);
    if(shooter==VF5 && get(a)!=0x85f7bac)return 0;
    if(shooter==VF5R && same(name,"_ZNSolsEPSt15basic_streambufIcSt11char_traitsIcEE")){
      // Copy the unread get area into the destination stream. SBQU uses
      // this overload to read the complete .a3da property text.
      if(!glSpan(b,16))return 0;
      U start=get(b+8),end=get(b+12);
      if(end<start || end-start>(8u<<20) || !glSpan(start,end-start))return 0;
      assign(obj,start,end-start,0);put(b+8,end);
      for(U i=0;i<STREAM_COUNT;i++)if(streams[i].self==b-8)streams[i].pos=streams[i].size;
    }else if(writeBytes){
      if(n && !glSpan(b,n))return 0;
      assign(obj,b,n,1);
    }else if(writeChar){
      *address(CAB_SYS+0x6000)=b;assign(obj,CAB_SYS+0x6000,1,1);
    }else if(prefix(name,"_ZSt4endl")){
      *address((CAB_SYS+0x6000))=10;assign(obj,(CAB_SYS+0x6000),1,1);
    }else if(prefix(name,"_ZNSolsE")){
      U buf=(CAB_SYS+0x6000),p=buf+16,v=b;
      int neg=name[8]!='m' && (int)v<0;
      if(neg)v=0-v;
      do{*address(--p)=48+v%10;v/=10;}while(v);
      if(neg)*address(--p)='-';
      assign(obj,p,buf+16-p,1);
    }else if(prefix(name,"_ZStlsIc"))assign(obj,get(b),strsize(b),1);
    else assign(obj,b,length(b),1);
    U p=get(obj),end=p+strsize(obj);
    if(shooter==VF5){
      put(a+32,p);put(a+36,end);put(a+40,end);*result=a;return 1;
    }
    put(a+8,p);put(a+12,p);put(a+16,end);
    put(a+20,p);put(a+24,end);put(a+28,end);
    *result=a;return 1;
  }
  U file=prefix(name,"_ZNSt13basic_filebuf"),open=file&&prefix(name,"_ZNSt13basic_filebufIcSt11char_traitsIcEE4open");
  U check=same(name,"_ZNKSt12__basic_fileIcE7is_openEv");
  U string=prefix(name,"_ZNSt19basic_istringstream");
  U self=same(name,"_ZNSi5tellgEv")?b:check?a-64:file?a-8:a;
  InputStream *s=0;
  for(U i=0;i<STREAM_COUNT;i++){
    if(streams[i].self==self){s=streams+i;break;}
    if(!streams[i].self && !s)s=streams+i;
  }
  if((shooter==VF5 || shooter==VF5FS || shooter==VF5R || shooter==VT3) && same(name,"_ZNSt13basic_filebufIcSt11char_traitsIcEE5closeEv") &&
     (!s || s->self!=self)){*result=0;return 1;}
  if(!s||!self)return 0;
  if(open){
    U saved=boot.args[0],fd=0;boot.args[0]=b;
    int ok=fileIO("fopen",&fd,0);boot.args[0]=saved;
    if(!ok || fd<100 || fd>=100+FILE_COUNT)return 1;
    File *f=handles+fd-100;U size=f->size,id=f->id;f->id=0;
    if(size>((shooter==VF5FS || shooter==VF5R)?8u<<20:1048576u) || ((shooter==VF5FS || shooter==VF5R) && id>MAX_ENTRIES))return 0;
    U p=allocateBlock(size+1);
    if(!p)return 0;
    if(size && !readEntry(id,0,address(p),size)){releaseBlock(p);return 0;}
    *address(p+size)=0;
    *s=(InputStream){self,self+144,p,size,0};
    // The i386 ifstream vtable points back to its virtual basic_ios base.
    put(get(self)-12,144);put(s->ios+20,0);
    *result=a;return 1;
  }
  if(check){*result=s->self==self;return 1;}
  if(shooter==VF5FS && string && prefix(name,"_ZNSt19basic_istringstreamIcSt11char_traitsIcESaIcEEC1")){
    int fromString=prefix(name,"_ZNSt19basic_istringstreamIcSt11char_traitsIcESaIcEEC1ERKSs");
    U p=fromString?get(b):0x8bb24f4,size=fromString?strsize(b):0;
    if(size>(8u<<20) || !glSpan(p,size+1))return 0;
    if(p!=0x8bb24f4)put(p-4,get(p-4)+1);
    *s=(InputStream){self,self+48,p,size,0};
    put(self,0x8bb26fc);put(self+4,0);put(self+8,0x8bb2618);
    put(self+12,p);put(self+16,p);put(self+20,p+size);
    put(self+24,0);put(self+28,0);put(self+32,0);put(self+40,(fromString?n:b)|8);put(self+44,p);
    put(s->ios,0x8bb2710);put(s->ios+20,0);*result=self;return 1;
  }
  if(shooter==VF5R && string && prefix(name,"_ZNSt19basic_istringstreamIcSt11char_traitsIcESaIcEEC1")){
    int fromString=prefix(name,"_ZNSt19basic_istringstreamIcSt11char_traitsIcESaIcEEC1ERKSs");
    U p=fromString?get(b):0,size=fromString?strsize(b):0;
    if(fromString && p!=0x89a6d74)put(p-4,get(p-4)+1);
    if(!fromString){assign(self+44,0,0,0);p=get(self+44);}
    if(size>(8u<<20) || !glSpan(p,size+1))return 0;
    *s=(InputStream){self,self+48,p,size,0};
    put(self,0x89a6f8c);put(self+4,0);put(self+8,0x89a6e80);
    put(self+12,p);put(self+16,p);put(self+20,p+size);
    put(self+24,0);put(self+28,0);put(self+32,0);put(self+40,(fromString?n:b)|8);put(self+44,p);
    put(s->ios+120,self+8);put(s->ios,0x89a6fa0);put(s->ios+20,0);*result=self;return 1;
  }
  int extracting=prefix(name,"_ZNSi") || prefix(name,"_ZStrs") || prefix(name,"_ZSt7getline");
  if(shooter==VF5R && extracting && get(a)==0x89a6ff4){
    U p=get(a+48),size=strsize(a+48);
    if(size>(8u<<20) || !glSpan(p,size+1))return 0;
    if(s->self!=a || s->data!=p)*s=(InputStream){a,a+52,p,size,0};
  }
  if(shooter==VF5R && s->self==self && extracting && get(a)==0x89a6f8c && get(a+44)!=s->data){
    U p=get(a+44),size=strsize(a+44);
    if(!glSpan(p,size+1) || size>(8u<<20))return 0;
    s->data=p;s->size=size;s->pos=0;
  }
  if(string && prefix(name,"_ZNSt19basic_istringstreamIcSt11char_traitsIcESaIcEEC2")){
    // C2 receives the VTT before the string. Inline str() reads the
    // get area directly from basic_stringbuf inside the stream.
    U p=get(n),size=strsize(n);
    if(size>1048576 || !glSpan(p,size))return 0;
    *s=(InputStream){self,self+48,p,size,0};
    put(self,get(b));put(self+12,p);put(self+16,p);put(self+20,p+size);
    put(self+24,0);put(self+28,0);put(self+32,0);put(self+44,p);
    put(s->ios+20,0);return 1;
  }
  if((shooter==VF5FS || shooter==VF5R) && s->self!=self && prefix(name,"_ZNSi") && glSpan(a,8) && glSpan(get(a)-12,4)){
    U delta=get(get(a)-12),ios=a+delta;
    if(delta<8 || delta>512 || !glSpan(ios,124))return 0;
    U buf=get(ios+120);
    if(!glSpan(buf,16))return 0;
    U first=get(buf+4),p=get(buf+8),end=get(buf+12);
    if(first>p || p>end || !glSpan(first,end-first))return 0;
    *s=(InputStream){self,ios,first,end-first,p-first};
  }
  if(s->self!=self)return 0;
  *result=a;
  if(file||string){
    if(file)releaseBlock(s->data);
    s->self=0;return 1;
  }
  if(shooter==VF5FS || shooter==VF5R){
    if(same(name,"_ZNSi3getERc") || same(name,"_ZNSi4peekEv")){
      int peek=same(name,"_ZNSi4peekEv");
      put(a+4,0);
      if(s->pos>=s->size){
        put(s->ios+20,get(s->ios+20)|(peek?2:6));
        if(peek)*result=~0u;
      }else if(peek)*result=*address(s->data+s->pos);
      else{
        if(!glSpan(b,1))return 0;
        *address(b)=*address(s->data+s->pos++);put(a+4,1);
        if(get(a)==0x8bb26fc || (shooter==VF5R && get(a)==0x89a6f8c))put(a+16,s->data+s->pos);
      }
      return 1;
    }
    if(same(name,"_ZNSi3getEPcic")){
      if(!n || n>1048576 || !glSpan(b,n))return 0;
      U start=s->pos;
      while(s->pos<s->size && s->pos-start<n-1 && *address(s->data+s->pos)!=(B)boot.args[3])s->pos++;
      U count=s->pos-start;
      if(count)memcpy(address(b),address(s->data+start),count);
      *address(b+count)=0;put(a+4,count);
      put(s->ios+20,(s->pos==s->size?2:0)|(count?0:4));return 1;
    }
    if(same(name,"_ZNSi5seekgExSt12_Ios_Seekdir")){
      U dir=boot.args[3];
      uint64_t target=(dir==2?s->size:dir==1?s->pos:0)+(b|((uint64_t)n<<32));
      if(dir>2 || target>s->size)put(s->ios+20,4);
      else{s->pos=(U)target;put(s->ios+20,0);}
      return 1;
    }
  }
  if(same(name,"_ZNSi5seekgElSt12_Ios_Seekdir")){
    int64_t pos=(int64_t)(n==2?s->size:n==1?s->pos:0)+(int)b;
    if(n>2 || pos<0 || pos>s->size)put(s->ios+20,4);
    else{s->pos=(U)pos;put(s->ios+20,0);}
    return 1;
  }
  if(same(name,"_ZNSi5tellgEv")){
    put(a,s->pos);put(a+4,0);put(a+8,0);if(shooter==VF5FS)put(a+12,0);return 1;
  }
  if(same(name,"_ZNSi4readEPci")){
    U take=n<s->size-s->pos?n:s->size-s->pos;
    if(take && !glSpan(b,take))return 0;
    if(take)memcpy(address(b),address(s->data+s->pos),take);
    s->pos+=take;put(a+4,take);
    if(take<n)put(s->ios+20,6);
    return 1;
  }
  if((shooter==VF5 || shooter==VF5FS || shooter==VF5R) && same(name,"_ZStrsIcSt11char_traitsIcEERSt13basic_istreamIT_T0_ES6_RS3_")){
    // Respect noskipws when reading single characters from scene data.
    if(!glSpan(b,1))return 0;
    if(shooter!=VF5R || (get(s->ios+12)&0x1000))
      while(s->pos<s->size && *address(s->data+s->pos)<=32)s->pos++;
    if(s->pos==s->size)put(s->ios+20,6);
    else *address(b)=*address(s->data+s->pos++);
    return 1;
  }
  if(prefix(name,"_ZStrsIcSt11char_traitsIcESaIcEE")){
    while(s->pos<s->size && *address(s->data+s->pos)<=32)s->pos++;
    U first=s->pos;
    while(s->pos<s->size && *address(s->data+s->pos)>32)s->pos++;
    assign(b,s->data+first,s->pos-first,0);
    put(s->ios+20,s->pos==first?6:s->pos==s->size?2:0);
    return 1;
  }
  if((shooter==VF5 || shooter==VF5FS || shooter==VF5R) && same(name,"_ZNSi7getlineEPcic")){
    U start=s->pos;
    if(!n || n>1048576 || !glSpan(b,n))return 0;
    while(s->pos<s->size && s->pos-start<n-1 && *address(s->data+s->pos)!=(B)boot.args[3])s->pos++;
    U used=s->pos-start;
    memcpy(address(b),address(s->data+start),used);*address(b+used)=0;
    if(s->pos==s->size)put(s->ios+20,used?2:6);
    else if(*address(s->data+s->pos)==(B)boot.args[3])s->pos++;
    else put(s->ios+20,4);
    put(a+4,s->pos-start);return 1;
  }
  if(same(name,"_ZNSi5ungetEv")){
    if(s->pos)s->pos--;
    put(s->ios+20,0);return 1;
  }
  if(same(name,"_ZNSi3getEv")){
    if(s->pos==s->size){put(s->ios+20,6);*result=~0u;}
    else *result=*address(s->data+s->pos++);
    return 1;
  }
  if(prefix(name,"_ZSt7getline")||same(name,"_ZNSi6ignoreEii")){
    U start=s->pos,lim=prefix(name,"_ZSt7getline")?s->size:b;
    while(s->pos<s->size && s->pos-start<lim && *address(s->data+s->pos)!=(B)n)s->pos++;
    if(prefix(name,"_ZSt7getline"))assign(b,s->data+start,s->pos-start,0);
    if(s->pos==s->size)put(s->ios+20,start==s->pos?6:2);
    else if(s->pos-start<lim)s->pos++;
    return 1;
  }
  if(prefix(name,"_ZNSirsER")){
    U p=s->data+s->pos;
    while(p<s->data+s->size && *address(p)<=32)p++;
    int neg=*address(p)=='-';if(neg||*address(p)=='+')p++;
    U start=p;double v=0,step=1;
    while((U)(*address(p)-48)<10)v=v*10+(*address(p++)-48);
    if(*address(p)=='.'){p++;while((U)(*address(p)-48)<10){step*=0.1;v+=step*(*address(p++)-48);}}
    if(start==p)put(s->ios+20,4);
    else if(name[9]=='b')*address(b)=v!=0;
    else if((shooter==VF5 || shooter==VF5FS || shooter==VF5R) && name[9]=='d')write64(b,neg?-v:v);
    else if((shooter==VF5 || shooter==VF5FS || shooter==VF5R) && (name[9]=='s'||name[9]=='t')){
      U val=neg?0u-(U)v:(U)v;*address(b)=val;*address(b+1)=val>>8;
    }
    else put(b,name[9]=='f'?bits(neg?-v:v):(neg?0u-(U)v:(U)v));
    s->pos=p-s->data;return 1;
  }
  return 0;
}
