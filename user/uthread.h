// User-level threads (A3+4 Part 2). Cooperative: threads switch only
// inside thread_yield(), thread_exit() and thread_join().

#define UTHREAD_MAX   8     // threads at a time, counting thread 0
#define UTHREAD_STACK 8192  // bytes of stack per created thread

// Callee-saved registers, saved and restored by thread_switch().
struct context {
  uint64 ra;
  uint64 sp;
  uint64 s0;
  uint64 s1;
  uint64 s2;
  uint64 s3;
  uint64 s4;
  uint64 s5;
  uint64 s6;
  uint64 s7;
  uint64 s8;
  uint64 s9;
  uint64 s10;
  uint64 s11;
};

void thread_switch(struct context *old, struct context *new);

void thread_init(void);
int  thread_create(void (*fn)(void *), void *arg);
void thread_yield(void);
void thread_exit(void) __attribute__((noreturn));
int  thread_join(int tid);
int  thread_self(void);

struct mutex {
  int locked;
};

void mutex_lock(struct mutex *m);
void mutex_unlock(struct mutex *m);
