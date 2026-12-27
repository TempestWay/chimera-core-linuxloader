// i386 libstdc++ tree node: color, parent, left, right.
// The red header caches the root, leftmost and rightmost nodes.
static void rbRotate(U x,U side,U head){
  U opp=20-side,y=get(x+opp),b=get(y+side),p=get(x+4);
  put(x+opp,b);
  if(b)put(b+4,x);
  put(y+4,p);
  put(p+(p==head?4:get(p+8)==x?8:12),y);
  put(y+side,x);
  put(x+4,y);
}
static void rbInsert(U left,U x,U p,U h){
  put(x,0);put(x+4,p);put(x+8,0);put(x+12,0);
  if(p==h){
    put(h+4,x);put(h+8,x);put(h+12,x);
  }else{
    U side=left?8:12;
    put(p+side,x);
    if(get(h+side)==p)put(h+side,x);
  }
  for(U i=0;i<128 && x!=get(h+4) && !boot.error;i++){
    p=get(x+4);
    if(get(p))break;
    U g=get(p+4),side=get(g+8)==p?8:12,opp=20-side,u=get(g+opp);
    if(u && !get(u)){
      put(p,1);put(u,1);put(g,0);x=g;continue;
    }
    if(get(p+opp)==x){rbRotate(p,side,h);x=p;p=get(x+4);}
    put(p,1);put(g,0);rbRotate(g,opp,h);break;
  }
  put(get(h+4),1);
}
static U rbNext(U x,U side){
  if(side==8 && !get(x) && get(get(x+4)+4)==x)return get(x+12);
  U y=get(x+side);
  if(y){
    for(U i=0;i<128 && !boot.error;i++){
      x=y;y=get(x+20-side);
      if(!y)return x;
    }
  }else{
    for(U i=0;i<128 && !boot.error;i++){
      y=get(x+4);
      if(get(y+side)!=x)return side==12 && get(x+side)==y?x:y;
      x=y;
    }
  }
  boot.error=4;return 0;
}

static U rbBlack(U n){return !n || get(n);}
static void rbReplace(U h,U target,U node){
  U parent=get(target+4);
  put(parent+(parent==h?4:get(parent+8)==target?8:12),node);
  if(node)put(node+4,parent);
}
// Relink the successor so iterators to surviving nodes remain valid.
static U rbErase(U z,U h){
  U l=get(z+8),right=get(z+12),parent=get(z+4),child=l?l:right;
  if(l && right){
    U y=rbNext(z,12);child=get(y+12);parent=get(y+4);
    if(parent==z)parent=y;
    else{
      rbReplace(h,y,child);
      put(y+12,right);put(right+4,y);
    }
    rbReplace(h,z,y);put(y+8,l);put(l+4,y);
    U old=get(y);put(y,get(z));put(z,old);
  }else rbReplace(h,z,child);
  if(get(z)){
    for(U i=0;i<128 && child!=get(h+4) && rbBlack(child) && !boot.error;i++){
      U side=child==get(parent+8)?8:12,opp=20-side,w=get(parent+opp);
      if(!w){boot.error=1;return z;}
      if(!get(w)){
        put(w,1);put(parent,0);rbRotate(parent,side,h);w=get(parent+opp);
      }
      U near=get(w+side),far=get(w+opp);
      if(rbBlack(near) && rbBlack(far)){
        put(w,0);child=parent;parent=get(parent+4);continue;
      }
      if(rbBlack(far)){
        put(near,1);put(w,0);rbRotate(w,opp,h);w=get(parent+opp);
      }
      put(w,get(parent));put(parent,1);put(get(w+opp),1);
      rbRotate(parent,side,h);break;
    }
    if(child)put(child,1);
  }
  for(U side=8;side<=12;side+=4){
    U n=get(h+4);
    for(U i=0;n && i<128 && get(n+side);i++)n=get(n+side);
    put(h+side,n?n:h);
  }
  return z;
}
