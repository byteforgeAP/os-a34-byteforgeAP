// vmstattest: checks vmstat() against sbrk, lazy sbrk, page faults and fork.
#include "kernel/types.h"
#include "kernel/riscv.h"
#include "kernel/vmstat.h"
#include "user/user.h"

static void
fail(char *msg)
{
  printf("vmstattest: FAIL %s\n", msg);
  exit(1);
}

static void
get(struct vmstat *st)
{
  if (vmstat(st) != 0)
    fail("vmstat returned an error");
  uint64 pages = (st->sz + PGSIZE - 1) / PGSIZE;
  if (st->resident + st->lazy != pages) {
    printf("sz %ld resident %ld lazy %ld\n", st->sz, st->resident, st->lazy);
    fail("resident + lazy != sz / PGSIZE rounded up");
  }
}

int
main(void)
{
  struct vmstat a, b, c;

  get(&a);
  printf("vmstattest: start sz %ld resident %ld lazy %ld ptpages %ld free %ld\n",
         a.sz, a.resident, a.lazy, a.ptpages, a.freepages);
  if (a.sz == 0 || a.resident == 0 || a.lazy != 0)
    fail("unexpected starting values");
  // root + one L1 + one L0 for user memory, + L1 + L0 for trampoline
  if (a.ptpages < 5)
    fail("expected at least 5 page-table pages");
  if (a.freepages == 0)
    fail("freepages should be positive");

  // Bad pointer -> -1.
  if (vmstat((struct vmstat *)0xffffffffff) != -1)
    fail("bad pointer should return -1");

  // Lazy sbrk raises sz but maps nothing.
  char *m = sbrklazy(10 * PGSIZE);
  if (m == SBRK_ERROR)
    fail("sbrklazy");
  get(&b);
  if (b.sz != a.sz + 10 * PGSIZE || b.resident != a.resident ||
      b.lazy != 10)
    fail("lazy sbrk accounting");

  // Touch 3 pages: they fault in and become resident.
  m[0] = 1;
  m[4 * PGSIZE] = 1;
  m[9 * PGSIZE + 100] = 1;
  get(&c);
  if (c.resident != b.resident + 3 || c.lazy != 7)
    fail("faulted-in pages should become resident");
  if (c.freepages > b.freepages - 3)
    fail("freepages should drop by at least 3");

  // Eager sbrk maps right away.
  get(&a);
  if (sbrk(2 * PGSIZE) == SBRK_ERROR)
    fail("sbrk");
  get(&b);
  if (b.resident != a.resident + 2 || b.lazy != a.lazy)
    fail("eager sbrk accounting");

  // A non-page-aligned sz rounds up.
  get(&a);
  sbrklazy(100);
  get(&b);
  if (b.sz != a.sz + 100 || b.resident + b.lazy != a.resident + a.lazy + 1)
    fail("partial page should round up");
  sbrk(-100);

  // A big lazy region is cheap and counted.
  get(&a);
  if (sbrklazy(1024 * PGSIZE) == SBRK_ERROR)
    fail("big sbrklazy");
  get(&b);
  if (b.lazy != a.lazy + 1024 || b.resident != a.resident)
    fail("big lazy region");
  if (b.freepages < a.freepages - 2)
    fail("lazy region should not use memory");

  // A fork child copies mapped pages only.
  int fds[2];
  pipe(fds);
  int pid = fork();
  if (pid == 0) {
    struct vmstat k;
    get(&k);
    write(fds[1], &k, sizeof(k));
    exit(0);
  }
  read(fds[0], &c, sizeof(c));
  wait(0);
  if (c.sz != b.sz || c.resident != b.resident || c.lazy != b.lazy)
    fail("fork child should match the parent's resident/lazy");

  printf("vmstattest: OK\n");
  exit(0);
}
