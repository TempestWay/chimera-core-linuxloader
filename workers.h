// Cooperative cdecl workers. Yield only at library call boundaries.
typedef struct {
  U regs[8], pc, wait, xmm[8][4], ft;
  double f[8];
  Packed packed[8];
  U parent, wake, carry, zero, sign, overflow, parity, control, status;
} Task;
static Task tasks[12];
static U current, created;
static void switchTo(U next) {
  Task *src = tasks + current, *dst = tasks + next;
  src->pc = ip;
  src->ft = top;
  src->carry=cf; src->zero=zf; src->sign=sf; src->overflow=of; src->parity=pf;
  src->control=cw; src->status=sw;
  cf=dst->carry; zf=dst->zero; sf=dst->sign; of=dst->overflow; pf=dst->parity;
  cw=dst->control; sw=dst->status;
  for (U i = 0; i < 8; i++) {
    src->packed[i]=mmx[i];mmx[i]=dst->packed[i];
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
  tasks[id].control = 0x37f;
  tasks[id].pc = fn;
  tasks[id].regs[4] = s;
  r[0] = 0;
  ip = pop();
  switchTo(id);
  return 1;
}

// The LXSYNC thread periodically wakes the streaming workers. A nested
// signal returns to its sender when the recipient sleeps or waits again.
static void resumeWorker(U id){
  tasks[id].parent=current;
  tasks[id].wake=0;
  switchTo(id);
}
static void tickWorkers(void){
  if(current)return;
  for(U id=1;id<=created;id++){
    if(tasks[id].wake && tasks[id].wake<=boot.frames){
      ip=boot.pc;
      resumeWorker(id);
      boot.pc=ip;
      boot.wakeups++;
      break;
    }
  }
}
