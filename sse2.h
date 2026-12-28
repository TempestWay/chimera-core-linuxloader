// i386 packed integer and double operations. Snapshot both operands
// first so aliased shuffles never see a partially updated register.
typedef union {B b[16];uint16_t w[8];U u[4];uint64_t q[2];double d[2];float f[4];} Vec;
static Vec xmm(U k){
  Vec v={.u={scalar[k],lanes[k][0],lanes[k][1],lanes[k][2]}};
  return v;
}
static void setXmm(U k,Vec v){
  scalar[k]=v.u[0];for(U j=0;j<3;j++)lanes[k][j]=v.u[j+1];
}
static int sse2Op(U op,U m,U a){
  U k=m>>3&7,j=m&7;
  Vec x=xmm(k),y=xmm(j),z=x;
  if(op==0xc4){z.w[byte()&7]=readop(m,a,16);setXmm(k,z);return 1;}
  if(op==0xc5 && m>=192){r[k]=y.w[byte()&7];return 1;}
  if(op==0xd6){
    if(m<192){put(a,x.u[0]);put(a+4,x.u[1]);}
    else {x.q[1]=0;setXmm(j,x);}
    return 1;
  }
  if(op==0x13){put(a,x.u[0]);put(a+4,x.u[1]);return 1;}
  switch(op){
  case 0x12:case 0x14:case 0x15:case 0x50:case 0x58:case 0x59:case 0x5e:case 0x5a:case 0x5c:
  case 0x60:case 0x61:case 0x62:case 0x66:case 0x70:case 0x72:case 0x73:case 0x76:case 0xd7:
  case 0xd0:case 0x7c:case 0x7d:
  case 0xdb:case 0xdf:case 0xeb:case 0xfa:case 0xfd:case 0xfe:break;
  default:return 0;
  }
  if(m<192)for(U i=0;i<(op==0x12?2:4);i++)y.u[i]=get(a+4*i);
  switch(op){
  case 0xd0:z.d[0]=x.d[0]-y.d[0];z.d[1]=x.d[1]+y.d[1];break;
  case 0x7c:z.d[0]=x.d[0]+x.d[1];z.d[1]=y.d[0]+y.d[1];break;
  case 0x7d:z.d[0]=x.d[0]-x.d[1];z.d[1]=y.d[0]-y.d[1];break;
  case 0x12:z.q[0]=y.q[0];break;
  case 0x14:z.q[1]=y.q[0];break;
  case 0x15:z.q[0]=x.q[1];z.q[1]=y.q[1];break;
  case 0x50:r[k]=(y.u[1]>>31)|((y.u[3]>>31)<<1);return 1;
  case 0x58:case 0x59:case 0x5e:case 0x5c:
    for(U i=0;i<2;i++)z.d[i]=op==0x58?x.d[i]+y.d[i]:op==0x59?x.d[i]*y.d[i]:op==0x5e?x.d[i]/y.d[i]:x.d[i]-y.d[i];break;
  case 0x5a:z.f[0]=y.d[0];z.f[1]=y.d[1];z.q[1]=0;break;
  case 0x60:case 0x61:case 0x62:{
    U size=1u<<(op-0x60);
    for(U i=0;i<16;i++)z.b[i]=(i&size?y.b:x.b)[i/(2*size)*size+i%size];break;
  }
  case 0x70:{U mask=byte();for(U i=0;i<4;i++)z.u[i]=y.u[(mask>>(2*i))&3];break;}
  case 0x72:case 0x73:{
    U n=byte();z=y;
    if(op==0x72 && k==2)for(U i=0;i<4;i++)z.u[i]=n<32?y.u[i]>>n:0;
    else if(op==0x73 && (k==2||k==6))
      for(U i=0;i<2;i++)z.q[i]=n>=64?0:k==2?y.q[i]>>n:y.q[i]<<n;
    else if(op==0x73 && (k==3||k==7)){
      for(U i=0;i<16;i++){U src=k==3?i+n:i-n;z.b[i]=src<16?y.b[src]:0;}
    }else {boot.error=2;return 1;}
    k=j;break;
  }
  case 0xd7:r[k]=0;for(U i=0;i<16;i++)r[k]|=(y.b[i]>>7)<<i;return 1;
  case 0xfd:for(U i=0;i<8;i++)z.w[i]+=y.w[i];break;
  default:
    for(U i=0;i<4;i++){
      U l=x.u[i],v=y.u[i];
      z.u[i]=op==0x66?0u-((int32_t)l>(int32_t)v):op==0x76?0u-(l==v):op==0xdb?l&v:op==0xdf?~l&v:op==0xeb?l|v:op==0xfa?l-v:l+v;
    }
  }
  setXmm(k,z);return 1;
}
