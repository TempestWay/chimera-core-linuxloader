// Non-recursive Shell sort, using the ELF's cdecl comparator.
static struct {
  U base, count, width, compare, gap, i, j;
} sortState;
static void sortNext(int returning) {
#define S sortState
  if (returning) {
    sp += 8;
    if ((int32_t)r[0] > 0) {
      U right = S.base + S.j * S.width, left = right - S.gap * S.width;
      for (U i = 0; i < S.width; i++) {
        B x = *address(right + i);
        *address(right + i) = *address(left + i);
        *address(left + i) = x;
      }
      S.j -= S.gap;
    } else
      S.j = 0;
  }
  while (S.gap) {
    if (S.j >= S.gap) {
      push(S.base + S.j * S.width);
      push(S.base + (S.j - S.gap) * S.width);
      push(0xffffffac);
      ip = S.compare;
      return;
    }
    if (++S.i >= S.count) {
      S.gap /= 2;
      S.i = S.gap;
    }
    S.j = S.i;
  }
  ip = pop();
#undef S
}
static int sortStart(U a, U n, U width, U cmp) {
  if (sortState.gap || !width || width > 4096 || n > 65536 ||
      cmp - BASE >= sizeof image)
    return 0;
  sortState.base = a;
  sortState.count = n;
  sortState.width = width;
  sortState.compare = cmp;
  sortState.gap = sortState.i = sortState.j = n / 2;
  sortNext(0);
  return 1;
}
