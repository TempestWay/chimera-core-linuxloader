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
  if (created >= 11 || (current && shooter!=VT3))
    return 0;
  // SBXX uses more than 1 MiB on the main stack during initialization.
  // Keep the original top and all other titles' worker addresses stable.
  U id = ++created, s = 0xbfe00000u + id * 65536 - 20;
  if(shooter==VF5FS)s=STACK+id*(512u<<10)-20;
  if(ghost)s=GS_STACK_BASE+id*GS_STACK_SIZE-20;
  put(out, id + 1);
  put(s, 0xffffffd0);
  put(s + 4, param);
  // Tennis creates its input worker from another worker. Resume
  // the creator at the first yield before dispatching other tasks.
  tasks[id].parent=current;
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
// HOTD4 has two periodic streaming threads. Drain the ready set once
// per frame so the first sleeper cannot starve its sibling indefinitely.
static U readyWorkers;
static void dispatchReady(void){
  for(U id=1;id<=created;id++){
    if(!(readyWorkers & (1u<<id)))continue;
    readyWorkers &= ~(1u<<id);
    if(tasks[id].wake && tasks[id].wake<=boot.frames){
      resumeWorker(id);
      boot.wakeups++;
      return;
    }
  }
}
static void yieldWorker(void){
  switchTo(tasks[current].parent);
  if(gunGame && !current && readyWorkers)dispatchReady();
}
static void tickWorkers(void){
  if(current)return;
  if(gunGame){
    readyWorkers=0;
    for(U id=1;id<=created;id++)
      if(tasks[id].wake && tasks[id].wake<=boot.frames)readyWorkers|=1u<<id;
    ip=boot.pc;
    dispatchReady();
    boot.pc=ip;
    return;
  }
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
