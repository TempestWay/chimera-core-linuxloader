static U length(U p) {
  U n = 0;
  while (n < 1048576 && !boot.error && *address(p + n))
    n++;
  if (n == 1048576)
    boot.error = 1;
  return n;
}
static U strsize(U obj) {
  U data = get(obj);
  return data ? get(data - 12) : 0;
}
static void assign(U obj, U p, U n, int append) {
  U old = append ? strsize(obj) : 0;
  // SBXX wraps entire binary scene tables in length-delimited strings.
  U limit=(shooter==VF5FS || shooter==VF5R)?8u<<20:1048576u;
  if (old > limit || n > limit ||
      heap > BASE + sizeof image - old - n - 32) {
    boot.error = 1;
    return;
  }
  U dst = heap + 12, prev = append ? get(obj) : 0;
  put(heap, n + old);
  put(heap + 4, n + old);
  put(heap + 8, 0);
  for (U i = 0; i < old; i++)
    *address(dst + i) = *address(prev + i);
  for (U i = 0; i < n; i++)
    *address(dst + old + i) = *address(p + i);
  *address(dst + old + n) = 0;
  put(obj, dst);
  heap += (old + n + 16) & ~3u;
}
