// User-level thread library. All threads live inside one xv6 process;
// the kernel never knows they exist. Scheduling is cooperative: a
// thread runs until it calls into the library.

#include "kernel/types.h"
#include "user/user.h"
#include "user/uthread.h"

#define MAX_THREADS 8     // including thread 0 (main)
#define STACK_SIZE  8192  // bytes of stack per created thread

// Callee-saved registers, saved and loaded by thread_switch().
// The layout must match user/uthread_switch.S.
struct context {
  uint64 ra;
  uint64 sp;
  uint64 s0, s1, s2, s3, s4, s5, s6, s7, s8, s9, s10, s11;
};

enum tstate { FREE, RUNNABLE, EXITED };

struct thread {
  enum tstate state;
  struct context ctx;   // saved registers while not running
  void (*fn)(void *);   // start function and its argument
  void *arg;
};

extern void thread_switch(struct context *old, struct context *new);

static struct thread threads[MAX_THREADS];
static int current;       // id of the running thread
static int initialized;

// Thread 0 runs on the process's own stack; threads 1..7 use these.
static char stacks[MAX_THREADS][STACK_SIZE] __attribute__((aligned(16)));

void
thread_init(void)
{
  memset(threads, 0, sizeof(threads));
  threads[0].state = RUNNABLE;   // the caller (main) becomes thread 0
  current = 0;
  initialized = 1;
}

// Every new thread "returns" here from its first thread_switch(),
// already on its own stack.
static void
thread_start(void)
{
  struct thread *t = &threads[current];
  t->fn(t->arg);
  thread_exit();   // fn returned: exit as if it called thread_exit()
}

int
thread_create(void (*fn)(void *), void *arg)
{
  int id;
  struct thread *t;

  if(!initialized)
    thread_init();
  for(id = 1; id < MAX_THREADS; id++)
    if(threads[id].state == FREE)
      break;
  if(id == MAX_THREADS)
    return -1;   // all slots in use

  t = &threads[id];
  memset(&t->ctx, 0, sizeof(t->ctx));
  t->fn = fn;
  t->arg = arg;
  // Fake a saved context: the first switch to this thread loads sp =
  // top of its stack (stacks grow down) and "returns" to thread_start.
  t->ctx.ra = (uint64)thread_start;
  t->ctx.sp = (uint64)(stacks[id] + STACK_SIZE);
  t->state = RUNNABLE;   // does not run until someone yields
  return id;
}

// Id of the next RUNNABLE thread after the current one, in id order,
// wrapping around; -1 if there is none other than the current thread.
static int
next_runnable(void)
{
  int i, id;

  for(i = 1; i < MAX_THREADS; i++){
    id = (current + i) % MAX_THREADS;
    if(threads[id].state == RUNNABLE)
      return id;
  }
  return -1;
}

// Switch from the current thread to thread next.
static void
switch_to(int next)
{
  int prev = current;
  current = next;
  thread_switch(&threads[prev].ctx, &threads[next].ctx);
  // Back here once some thread switches to prev again.
}

void
thread_yield(void)
{
  int next;

  if(!initialized)
    return;
  next = next_runnable();
  if(next < 0)
    return;   // nobody else can run
  switch_to(next);
}

void
thread_exit(void)
{
  int next;

  if(!initialized)
    exit(0);
  threads[current].state = EXITED;   // stays until someone joins it
  next = next_runnable();
  if(next < 0)
    exit(0);   // no thread left to run: the process is done
  switch_to(next);
  // An EXITED thread is never switched back to.
  for(;;)
    ;
}

int
thread_join(int tid)
{
  if(!initialized || tid < 0 || tid >= MAX_THREADS || tid == current ||
     threads[tid].state == FREE)
    return -1;
  while(threads[tid].state != EXITED)
    thread_yield();
  threads[tid].state = FREE;   // free the slot for thread_create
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
  // Atomically set locked = 1 and get the old value. If it was already
  // 1, someone else holds the lock: let other threads run (the holder
  // among them) instead of spinning, then try again.
  while(__sync_lock_test_and_set(&m->locked, 1) != 0)
    thread_yield();
}

void
mutex_unlock(struct mutex *m)
{
  __sync_lock_release(&m->locked);
}
