// x87 FRNDINT uses the guest rounding control, independent of host FP mode.
static double roundX87(double x, U control) {
  double mag=__builtin_fabs(x);
  if (!(mag<0x1p52) || !mag) return x;
  uint64_t whole=(uint64_t)mag;
  double part=mag-(double)whole;
  switch ((control>>10)&3) {
    case 0: whole+=part>0.5 || (part==0.5 && (whole&1)); break;
    case 1: whole+=x<0 && part!=0; break;
    case 2: whole+=x>0 && part!=0; break;
  }
  return x<0?-(double)whole:(double)whole;
}
typedef union {
  double d;
  U u[2];
} Real;
static double read64(U p) {
  Real v = {.u = {get(p), get(p + 4)}};
  return v.d;
}
static void write64(U p, double d) {
  Real v = {.d = d};
  put(p, v.u[0]);
  put(p + 4, v.u[1]);
}
static double logarithm(double x) {
  Real v = {.d = x};
  int e = (v.u[1] >> 20) - 1023;
  v.u[1] = (v.u[1] & 0xfffff) | 0x3ff00000;
  double t = (v.d - 1) / (v.d + 1), sum = t, p = t;
  for (int i = 3; i < 37; i += 2) {
    p *= t * t;
    sum += p / i;
  }
  return e * 0.6931471805599453 + 2 * sum;
}
static double sine(double x) {
  if (x > 1e9 || x < -1e9)
    return 0;
  x -= (int)(x / 6.283185307179586) * 6.283185307179586;
  if (x > 3.141592653589793)
    x -= 6.283185307179586;
  if (x < -3.141592653589793)
    x += 6.283185307179586;
  double p = x, y = x;
  for (int i = 2; i <= 26; i += 2) {
    p *= -x * x / (i * (i + 1));
    y += p;
  }
  return y;
}
static double exponential(double x) {
  if (x > 700)
    x = 700;
  if (x < -700)
    x = -700;
  int n = (int)(x / 0.6931471805599453);
  x -= n * 0.6931471805599453;
  double y = 1;
  for (int i = 19; i; i--)
    y = 1 + y * x / i;
  Real scale = {.u = {0, (U)(1023 + n) << 20}};
  return y * scale.d;
}

static double angle(double y, double x) {
  const double pi = 3.141592653589793;
  if (x == 0)
    return y > 0 ? pi / 2 : y < 0 ? -pi / 2 : 0;
  double t = __builtin_fabs(y / x);
  int inv = t > 1;
  if (inv)
    t = 1 / t;
  double v = t / (1 + __builtin_sqrt(1 + t * t)), p = v, s = v;
  for (int i = 3; i <= 43; i += 2) {
    p *= -v * v;
    s += p / i;
  }
  s *= 2;
  if (inv)
    s = pi / 2 - s;
  if (x < 0)
    s = pi - s;
  return y < 0 ? -s : s;
}
