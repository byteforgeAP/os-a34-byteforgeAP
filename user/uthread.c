// User-level thread library (A3+4 Part 2).
//
// All threads live in one xv6 process; the kernel does not know about
// them. Scheduling is cooperative: a thread runs until it calls
// thread_yield(), thread_exit() or thread_join(). Thread 0 is main and
// runs on the process's own stack; threads 1..7 each get an 8192-byte
// stack from a static array.

#include "kernel/types.h"
#include "user/user.h"
#include "user/uthread.h"

enum tstate { T_FREE, T_RUNNABLE, T_RUNNING, T_EXITED };

struct thread {
  struct context ctx;   // saved registers while not running
  enum tstate state;
  void (*fn)(void *);   // start function and its argument
  void *arg;
};

static struct thread threads[UTHREAD_MAX];
static char stacks[UTHREAD_MAX][UTHREAD_STACK] __attribute__((aligned(16)));
static int current;      // id of the running thread
static int initialized;

void
thread_init(void)
{
  for (int i = 0; i < UTHREAD_MAX; i++)
    threads[i].state = T_FREE;
  current = 0;
  threads[0].state = T_RUNNING;
  initialized = 1;
}

// Next RUNNABLE thread in id order after the current one, wrapping
// around; -1 if there is none other than the current thread.
static int
next_runnable(void)
{
  for (int k = 1; k < UTHREAD_MAX; k++) {
    int id = (current + k) % UTHREAD_MAX;
    if (threads[id].state == T_RUNNABLE)
      return id;
  }
  return -1;
}

// Switch from the current thread to thread next. The caller has
// already set the current thread's new state.
static void
switch_to(int next)
{
  int prev = current;
  current = next;
  threads[next].state = T_RUNNING;
  thread_switch(&threads[prev].ctx, &threads[next].ctx);
  // back here when some thread switches to prev again
}

// First code a new thread runs: thread_switch() "returns" here on the
// thread's own stack. If fn returns, the thread exits.
static void
thread_start(void)
{
  struct thread *t = &threads[current];
  t->fn(t->arg);
  thread_exit();
}

int
thread_create(void (*fn)(void *), void *arg)
{
  if (!initialized)
    thread_init();

  for (int id = 1; id < UTHREAD_MAX; id++) {
    struct thread *t = &threads[id];
    if (t->state != T_FREE)
      continue;
    memset(&t->ctx, 0, sizeof(t->ctx));
    t->ctx.ra = (uint64)thread_start;
    t->ctx.sp = (uint64)(stacks[id] + UTHREAD_STACK);  // stack grows down
    t->fn = fn;
    t->arg = arg;
    t->state = T_RUNNABLE;   // runs when someone yields
    return id;
  }
  return -1;
}

void
thread_yield(void)
{
  if (!initialized)
    return;
  int next = next_runnable();
  if (next < 0)
    return;   // nobody else to run
  threads[current].state = T_RUNNABLE;
  switch_to(next);
}

void
thread_exit(void)
{
  if (!initialized)
    exit(0);
  threads[current].state = T_EXITED;   // slot stays until joined
  int next = next_runnable();
  if (next < 0)
    exit(0);  // no thread left to run: the process ends
  switch_to(next);
  // an exited thread is never switched back to
  exit(0);
}

int
thread_join(int tid)
{
  if (!initialized || tid < 0 || tid >= UTHREAD_MAX || tid == current ||
      threads[tid].state == T_FREE)
    return -1;

  // Every thread that has not exited is runnable, so yielding lets
  // tid run until it exits.
  while (threads[tid].state == T_RUNNABLE || threads[tid].state == T_RUNNING)
    thread_yield();

  if (threads[tid].state != T_EXITED)
    return -1;   // another thread joined it first
  threads[tid].state = T_FREE;
  return 0;
}

int
thread_self(void)
{
  return current;
}

void
mutex_lock(struct mutex *m)
{
  // test-and-set is atomic, so two threads can never both see 0
  while (__sync_lock_test_and_set(&m->locked, 1) != 0)
    thread_yield();
}

void
mutex_unlock(struct mutex *m)
{
  __sync_lock_release(&m->locked);
}
