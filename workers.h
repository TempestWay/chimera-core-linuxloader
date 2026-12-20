// Cooperative cdecl workers. Yield only at library call boundaries.
typedef struct {
  U regs[8], pc, wait, xmm[8][4], ft;
  double f[8];
} Task;
static Task tasks[12];
static U current, created;
static void switchTo(U next) {
  Task *src = tasks + current, *dst = tasks + next;
  src->pc = ip;
  src->ft = top;
  for (U i = 0; i < 8; i++) {
    src->regs[i] = r[i];
    r[i] = dst->regs[i];
    src->f[i] = fp[i];
    fp[i] = dst->f[i];
    src->xmm[i][0] = scalar[i];
    scalar[i] = dst->xmm[i][0];
    for (U j = 0; j < 3; j++) {
      src->xmm[i][j + 1] = lanes[i][j];
      lanes[i][j] = dst->xmm[i][j + 1];
    }
  }
  ip = dst->pc;
  top = dst->ft;
  current = next;
}
static int launch(U out, U fn, U param) {
  if (created >= 11 || current)
    return 0;
  U id = ++created, s = STACK + id * 65536 - 20;
  put(out, id + 1);
  put(s, 0xffffffd0);
  put(s + 4, param);
  tasks[id].pc = fn;
  tasks[id].regs[4] = s;
  r[0] = 0;
  ip = pop();
  switchTo(id);
  return 1;
}
