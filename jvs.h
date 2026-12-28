static U sense = 3, reply, replySize, coins;
static int jvs(U p) {
  U src = get(p + 4), len = get(p + 8), dst = get(p + 12), cap = get(p + 16);
  if (src > sizeof shared - 512 || dst > sizeof shared - 512 || len < 4 ||
      len > 512)
    return 0;
  for (int j = 0; j < 4; j++)
    boot.pkt[j] = word(shared + src + j * 4);
  B in[520] = {0}, out[512] = {0, 0, 1};
  U size = 0, w = 3;
  for (U i = 1; i < len; i++) {
    B c = shared[src + i];
    if (c == 0xd0 && i + 1 < len)
      c = 1 + shared[src + (++i)];
    in[size++] = c;
  }
  if (size < 3 || in[1] + 2 > size)
    return 0;
  for (U i = 2; i < 1u + in[1];) {
    U cmd = in[i++];
    boot.jvs = cmd;
    if (w > 180)
      return 0;
    if (cmd == 0xf0) {
      sense = 3;
      i++;
      continue;
    }
    out[w++] = 1;
    switch (cmd) {
    case 0xf1:
      sense = 1;
      i++;
      break;
    case 0x10: {
      if(shooter){
        const char board[]="SEGA CORPORATION;I/O BD JVS;837-14572;Ver1.00;2005/10";
        for(U j=0;j<sizeof board;j++)out[w++]=board[j];
        break;
      }
      const char id[] =
          "SEGA ENTERPRISESLTD.;I/O BD JVS;837-13551;Ver1.00;98/10";
      for (U j = 0; j < sizeof id; j++)
        out[w++] = id[j];
      break;
    }
    case 0x11:
      out[w++] = shooter?19:17;
      break;
    case 0x12:
      out[w++] = 48;
      break;
    case 0x13:
      out[w++] = 16;
      break;
    case 0x14: {
      const B features[] = {1, 2, 13, 0,    2, 2, 0, 0, 3,
                            8, 8, 0,  0x12, 6, 0, 0, 0};
      const B type3[] = {1,2,14,0,2,2,0,0,3,8,10,0,0x12,20,0,0,0};
      if(rambo||shooter){
        for(U j=0;j<sizeof type3;j++)out[w++]=type3[j];
        break;
      }
      for (U j = 0; j < sizeof features; j++)
        out[w++] = features[j];
      break;
    }
    case 0x15:
      while (i < size && in[i++]) {
      }
      break;
    case 0x20: {
      U players = in[i++], bytes = in[i++];
      if (players > 2 || bytes > 4)
        return 0;
      out[w++] = (keys & 8) << 4;
      if(PAD_GAME){
        U buttons=((keys&1)<<7)|((keys&4)<<4),more=0;
        if(shooter==OR2){
          buttons|=((keys>>8)&1)*2+((keys>>9)&1);
          more=(keys&1024)?128:0;
        }else{
          for(U bit=0;bit<6;bit++)if(keys&(16u<<bit))buttons|=32u>>bit;
          more=(keys&1024)?128:0;
        }
        if(shooter==OR2){
          boot.controls[7][0]++;
          boot.controls[7][1]=boot.frames;
          if(keys&1){boot.controls[7][2]++;boot.controls[7][3]=boot.frames;}
          boot.controls[7][4]=coins;boot.controls[7][5]=buttons;
        }
        for(U player=0;player<players;player++)
          for(U z=0;z<bytes;z++)out[w++]=player?0:z==0?buttons:z==1?more:0;
        break;
      }
      for (U j = 0; j < players; j++)
        for (U k = 0; k < bytes; k++)
          out[w++] = j        ? 0
                     : k == 0 ? ((keys & 1) << 7) | ((keys & 4) << 4) |
                                    ((keys & 16) >> 3) | ((keys & 32) >> 5)
                     : k == 1 ? ((keys & 64) << 1) | (ghost?(keys & 128)>>1:0)
                              : 0;
      break;
    }
    case 0x21: {
      U count = in[i++];
      if (count > 2)
        return 0;
      for (U j = 0; j < count; j++) {
        out[w++] = j ? 0 : coins >> 8;
        out[w++] = j ? 0 : coins;
      }
      break;
    }
    case 0x22: {
      U count = in[i++];
      if (count > 8)
        return 0;
      for (U j = 0; j < count; j++) {
        if(shooter==OR2){
          U pos=j==0?((keys&48)==16?0:(keys&48)==32?1023:512):
                j==1 && (keys&64)?1023:j==2 && (keys&128)?1023:0;
          out[w++]=pos>>2;out[w++]=pos<<6;continue;
        }
        if(rambo && j<2){
          // Type 3 JVS has ten significant bits, left aligned in a 16-bit word.
          // Factory P1 calibration points from Controller Adjustment.
          // The edge targets are 32 pixels inside the native viewport.
          // Keep this transfer fixed so user calibration is applied once by the game.
          int pos=aim[j],half=j?384:680,center=j?136:124;
          int extent=j?(pos<0?100:101):(pos<0?104:106);
          int scale=(half-32)*10000;
          int64_t delta=(int64_t)pos*half*extent*4;
          int raw=center*4+(delta+(pos<0?-scale/2:scale/2))/scale;
          U value=(raw<0?0:raw>1023?1023:raw)<<6;
          out[w++]=value>>8;out[w++]=value;
          continue;
        }
        if(shooter && j<2){
          U axis=shooter==LGJ?1-j:j;
          U raw=((aim[axis]+10000)*1023+10000)/20000;
          out[w++]=raw>>2;out[w++]=raw<<6;
          continue;
        }
        U v = 128;
        if(gunGame){
          if(j<2)v=((aim[j]+10000)*255+10000)/20000;
          if(j==4 && (keys&32))v=255;
        }else if (j < 3) {
          U pair = keys >> (7 + 2 * j) & 3;
          if (pair == 1)
            v = j == 2 ? 255 : 0;
          if (pair == 2)
            v = j == 2 ? 0 : 255;
        }
        out[w++] = v;
        out[w++] = 0;
      }
      break;
    }
    case 0x30:
    case 0x35: {
      U val = in[i + 1] * 256 + in[i + 2];
      i += 3;
      coins = cmd == 0x35 ? coins + val : coins > val ? coins - val : 0;
      break;
    }
    case 0x32: {
      U n = in[i++];
      i += n;
      break;
    }
    default:
      return 0;
    }
  }
  // Keep the switch, axis and coin reports for the first eight frames.
  if (boot.frames && boot.frames <= 8 && in[2] == 0x20 && w >= 29 &&
      in[3] == 2 && in[4] == 2 && in[5] == 0x22 && in[6] == 8) {
    U *sample = boot.controls[boot.frames-1];
    sample[0] = keys;
    sample[1] = out[4];
    sample[2] = (out[5]<<8) | out[6];
    sample[3] = out[10]; sample[4] = out[12]; sample[5] = out[14];
    sample[6] = in[7]==0x21 && in[8]>0 ? (out[27]<<8)|out[28] : 0;
    sample[7] = ports[0x538];
  }
  out[1] = w - 1;
  B sum = 0;
  for (U i = 0; i < w; i++)
    sum += out[i];
  out[w++] = sum;
  reply = dst;
  replySize = 1;
  shared[dst] = 0xe0;
  for (U i = 0; i < w; i++) {
    B c = out[i];
    if (c == 0xd0 || c == 0xe0) {
      shared[dst + replySize++] = 0xd0;
      c--;
    }
    shared[dst + replySize++] = c;
  }
  return replySize <= cap;
}
