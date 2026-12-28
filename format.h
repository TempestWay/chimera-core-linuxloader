static U format(U dst, U cap, U fmt, U args) {
  U pos = 0;
#define OUT(c)                                                                 \
  do {                                                                         \
    if (pos + 1 < cap)                                                         \
      *address(dst + pos) = (c);                                               \
    pos++;                                                                     \
  } while (0)
  for (U i = 0; i < 2048 && !boot.error; i++) {
    B c = *address(fmt + i);
    if (!c)
      break;
    if (c != '%') {
      OUT(c);
      continue;
    }
    c = *address(fmt + (++i));
    if (c == '%') {
      OUT(c);
      continue;
    }
    int space=c==' ';
    if(space)c=*address(fmt+(++i));
    U pad = c == '0' ? '0' : ' ', width = 0;
    while (c >= '0' && c <= '9') {
      width = 10 * width + c - '0';
      c = *address(fmt + (++i));
      if (width > 8192) {
        boot.error = 6;
        break;
      }
    }
    U prec = 6, stringLimit = 65536;
    if (c == '.') {
      if (*address(fmt+i+1)=='*' && *address(fmt+i+2)=='s') {
        U limit=get(args);
        args+=4;
        if(limit<stringLimit)stringLimit=limit;
        i++;
      }
      prec = 0;
      c = *address(fmt + (++i));
      while (c >= '0' && c <= '9') {
        prec = 10 * prec + c - '0';
        c = *address(fmt + (++i));
        if (prec > 12) {
          boot.error = 6;
          return 0;
        }
      }
    }
    // i386 long is one argument word, just like int.
    if (PAD_GAME && c=='l' && *address(fmt+i+1)!='l')c=*address(fmt+(++i));
    if (c == 'f') {
      double x = read64(args);
      args += 8;
      int neg = x < 0;
      if (neg)
        x = -x;
      uint64_t scale = 1;
      for (U j = 0; j < prec; j++)
        scale *= 10;
      if (!(x * scale < 1e19))
        x = 0;
      uint64_t u = (uint64_t)(x * scale + 0.5);
      B digits[32];
      U count = 0;
      do {
        if (prec && count == prec)
          digits[count++] = '.';
        digits[count++] = '0' + u % 10;
        u /= 10;
      } while (u || count <= prec);
      if (neg)
        digits[count++] = '-';
      while (width > count && width <= 8192) {
        OUT(pad);
        width--;
      }
      while (count) {
        count--;
        OUT(digits[count]);
      }
      continue;
    }
    U v = get(args);
    args += 4;
    if (c == 's') {
      for (U j = 0; j < stringLimit && !boot.error; j++) {
        B ch = *address(v + j);
        if (!ch)
          break;
        OUT(ch);
      }
    } else if (c == 'c' || c == 'C') {
      OUT(v);
    } else if (c == 'd' || c == 'u' || c == 'x' || c == 'X' || c == 'i') {
      U radix = c == 'x' || c == 'X' ? 16 : 10;
      char buf[16];
      U n = 0;
      if ((c == 'i' || c == 'd') && (int32_t)v < 0) {
        OUT('-');
        v = 0 - v;
      }else if(space && (c=='d'||c=='i')){OUT(' ');}
      do {
        buf[n++] =
            (c == 'X' ? "0123456789ABCDEF" : "0123456789abcdef")[v % radix];
        v /= radix;
      } while (v);
      while (width > n && width <= 8192) {
        OUT(pad);
        width--;
      }
      while (n) {
        n--;
        OUT(buf[n]);
      }
    } else {
      boot.error = 6;
      break;
    }
  }
  if (cap)
    *address(dst + (pos < cap ? pos : cap - 1)) = 0;
#undef OUT
  return pos;
}
