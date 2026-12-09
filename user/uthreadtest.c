// uthreadtest (built as the "uthread" program): tests for the
// user-level thread library in user/uthread.c.
#include "kernel/types.h"
#include "user/user.h"
#include "user/uthread.h"

static void
fail(char *msg)
{
  printf("uthread: FAIL %s\n", msg);
  exit(1);
}

// ---- ids, limits and join errors ----
static int ran[UTHREAD_MAX];

static void
mark(void *arg)
{
  ran[(int)(uint64)arg] = 1;
}

static void
test_ids(void)
{
  thread_init();
  if (thread_self() != 0)
    fail("main should be thread 0");
  memset(ran, 0, sizeof(ran));
  for (int i = 1; i < UTHREAD_MAX; i++) {
    int tid = thread_create(mark, (void *)(uint64)i);
    if (tid != i)
      fail("ids should be 1..7 in order");
  }
  if (thread_create(mark, 0) != -1)
    fail("8th thread should fail");
  for (int i = 1; i < UTHREAD_MAX; i++)
    if (ran[i])
      fail("a new thread ran before anyone yielded");
  if (thread_join(0) != -1)
    fail("join self should be -1");
  if (thread_join(8) != -1 || thread_join(-1) != -1)
    fail("join of a bad id should be -1");
  for (int i = 1; i < UTHREAD_MAX; i++)
    if (thread_join(i) != 0)
      fail("join should return 0");
  for (int i = 1; i < UTHREAD_MAX; i++)
    if (!ran[i])
      fail("a thread never ran");
  if (thread_join(3) != -1)
    fail("joining an already joined thread should be -1");
  // Slots are free again.
  for (int i = 1; i < UTHREAD_MAX; i++)
    if (thread_create(mark, (void *)(uint64)i) != i)
      fail("slots should be reusable after join");
  for (int i = 1; i < UTHREAD_MAX; i++)
    thread_join(i);
  printf("uthread: ids and limits OK\n");
}

// ---- scheduling order ----
static char order[64];
static int norder;

static void
logger(void *arg)
{
  for (int i = 0; i < 3; i++) {
    order[norder++] = '0' + thread_self();
    thread_yield();
  }
}

static void
test_order(void)
{
  thread_init();
  norder = 0;
  int a = thread_create(logger, 0);
  int b = thread_create(logger, 0);
  int c = thread_create(logger, 0);
  for (int r = 0; r < 4; r++) {
    order[norder++] = '0';
    thread_yield();
  }
  order[norder] = 0;
  thread_join(a);
  thread_join(b);
  thread_join(c);
  printf("uthread: order %s\n", order);
  if (strcmp(order, "0123012301230") != 0)
    fail("threads did not run round-robin in id order");
  // Alone, yield returns at once.
  thread_yield();
  if (thread_self() != 0)
    fail("lone yield");
}

// ---- own stacks: deep recursion with yields inside ----
struct sumarg {
  int n;
  int result;
};

static int
rsum(int n)
{
  volatile char pad[64];   // use some stack in every frame
  pad[0] = n;
  if (n == 0)
    return 0;
  if (n % 5 == 0)
    thread_yield();
  return n + rsum(n - 1) + (pad[0] - (char)n);
}

static void
summer(void *arg)
{
  struct sumarg *s = arg;
  s->result = rsum(s->n);
}

static void
test_stacks(void)
{
  struct sumarg s[4] = {{30, 0}, {40, 0}, {50, 0}, {35, 0}};
  int tid[4];
  thread_init();
  for (int i = 0; i < 4; i++)
    tid[i] = thread_create(summer, &s[i]);
  // main (thread 0) runs on xv6's single 4 KB user stack page, so keep
  // its recursion shallow; the created threads have 8 KB stacks.
  int mine = rsum(20);
  for (int i = 0; i < 4; i++)
    if (thread_join(tid[i]) != 0)
      fail("join in stack test");
  for (int i = 0; i < 4; i++)
    if (s[i].result != s[i].n * (s[i].n + 1) / 2)
      fail("a thread's stack was corrupted");
  if (mine != 20 * 21 / 2)
    fail("main's stack was corrupted");
  printf("uthread: separate stacks OK\n");
}

// ---- mutex ----
static struct mutex mu;
static int counter, inside, overlap;

static void
incr(void *arg)
{
  for (int i = 0; i < 50; i++) {
    mutex_lock(&mu);
    if (++inside != 1)
      overlap = 1;
    int t = counter;
    thread_yield();   // others try to lock while we hold it
    counter = t + 1;
    inside--;
    mutex_unlock(&mu);
    thread_yield();
  }
}

static void
test_mutex(void)
{
  int tid[4];
  thread_init();
  mu.locked = 0;
  counter = inside = overlap = 0;
  for (int i = 0; i < 4; i++)
    tid[i] = thread_create(incr, 0);
  for (int i = 0; i < 4; i++)
    thread_join(tid[i]);
  printf("uthread: mutex counter %d\n", counter);
  if (overlap || counter != 200)
    fail("mutex did not give mutual exclusion");
  if (mu.locked)
    fail("mutex left locked");
}

// ---- thread_exit ----
static int after_exit;

static void
quitter(void *arg)
{
  thread_yield();
  thread_exit();
  after_exit = 1;   // never reached
}

static void
lastword(void *arg)
{
  int fd = (int)(uint64)arg;
  thread_yield();
  thread_yield();
  write(fd, "ok", 2);
}

static void
test_exit(void)
{
  thread_init();
  after_exit = 0;
  int t = thread_create(quitter, 0);
  if (thread_join(t) != 0 || after_exit)
    fail("thread_exit should not return");

  // Thread 0 calls thread_exit(): the other thread still runs, and the
  // process ends when it finishes.
  int fds[2];
  pipe(fds);
  int pid = fork();
  if (pid == 0) {
    close(fds[0]);
    thread_init();
    thread_create(lastword, (void *)(uint64)fds[1]);
    thread_exit();
  }
  close(fds[1]);
  char buf[4] = {0};
  int n = read(fds[0], buf, sizeof(buf));
  close(fds[0]);
  int st = -1;
  wait(&st);
  if (n != 2 || strcmp(buf, "ok") != 0 || st != 0)
    fail("process should finish its threads after thread 0 exits");
  printf("uthread: thread_exit OK\n");
}

int
main(void)
{
  test_ids();
  test_order();
  test_stacks();
  test_mutex();
  test_exit();
  printf("uthread: OK\n");
  exit(0);
}
