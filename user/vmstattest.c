// Tests for the vmstat system call.
#include "kernel/types.h"
#include "kernel/riscv.h"
#include "kernel/vmstat.h"
#include "user/user.h"

int failures;

void
check(char *what, int ok)
{
  printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
  if(!ok)
    failures++;
}

void
get(struct vmstat *st)
{
  if(vmstat(st) < 0){
    printf("FAIL: vmstat returned -1\n");
    exit(1);
  }
}

void
show(char *label, struct vmstat *st)
{
  printf("%s: sz=%lu resident=%lu lazy=%lu ptpages=%lu freepages=%lu\n",
         label, st->sz, st->resident, st->lazy, st->ptpages, st->freepages);
}

// resident + lazy must cover sz, rounded up to whole pages.
int
adds_up(struct vmstat *st)
{
  return st->resident + st->lazy == (st->sz + PGSIZE - 1) / PGSIZE;
}

int
main(void)
{
  struct vmstat a, b;
  char *p;
  int i;

  get(&a);
  show("start", &a);
  check("sz matches sbrk(0)", a.sz == (uint64)sbrk(0));
  check("resident + lazy = sz pages", adds_up(&a));
  check("nothing lazy at start", a.lazy == 0);
  check("at least root + 2 more page-table pages", a.ptpages >= 3);

  // Lazy growth: sz goes up, nothing is allocated yet.
  p = sbrklazy(10 * PGSIZE);
  get(&b);
  show("sbrklazy(10 pages)", &b);
  check("lazy +10", b.lazy == a.lazy + 10);
  check("resident unchanged", b.resident == a.resident);
  check("still adds up", adds_up(&b));

  // Touch 3 of them: they become resident.
  p[0] = 1;
  p[4 * PGSIZE] = 1;
  p[9 * PGSIZE] = 1;
  get(&b);
  show("touched 3", &b);
  check("touching moves 3 pages lazy -> resident",
        b.lazy == a.lazy + 7 && b.resident == a.resident + 3);
  check("still adds up", adds_up(&b));

  // Eager growth allocates real pages and uses up free memory.
  get(&a);
  sbrk(5 * PGSIZE);
  get(&b);
  show("sbrk(5 pages)", &b);
  check("resident +5", b.resident == a.resident + 5);
  check("freepages dropped by >= 5", a.freepages - b.freepages >= 5);

  // A size that is not page-aligned rounds up.
  sbrk(100);
  get(&b);
  show("sbrk(100)", &b);
  check("partial page still adds up", adds_up(&b));

  // A big lazy region far away needs more page-table pages once touched.
  get(&a);
  p = sbrklazy(4 * 1024 * 1024);
  p[4 * 1024 * 1024 - 1] = 1;
  get(&b);
  show("4 MB lazy, touched last byte", &b);
  check("new page-table page(s) appear", b.ptpages > a.ptpages);
  check("still adds up", adds_up(&b));

  check("bad pointer returns -1",
        vmstat((struct vmstat *)0xffffffffffULL) == -1);
  check("read-only pointer returns -1", vmstat((struct vmstat *)main) == -1);

  (void)i;
  if(failures == 0)
    printf("vmstattest: OK\n");
  else
    printf("vmstattest: %d FAILED\n", failures);
  exit(failures ? 1 : 0);
}
