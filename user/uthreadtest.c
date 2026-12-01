// Tests for the user-level thread library.
#include "kernel/types.h"
#include "user/user.h"
#include "user/uthread.h"

int failures;

void
check(char *what, int ok)
{
  printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
  if(!ok)
    failures++;
}

// --- order of execution -------------------------------------------------

char order[64];
int norder;

void
logger(void *arg)
{
  int i;
  for(i = 0; i < 3; i++){
    order[norder++] = '0' + thread_self();
    thread_yield();
  }
}

// --- separate stacks and saved registers --------------------------------

int results[8];

// Recurses with yields at every level, so every thread has a deep
// stack in use at once and its s-registers must survive each switch.
int
deep(int n)
{
  volatile char pad[256];   // use real stack space
  int r;

  pad[0] = n;
  if(n == 0)
    return 0;
  thread_yield();
  r = deep(n - 1) + n + pad[0] - n;
  return r;
}

void
stacker(void *arg)
{
  int id = (int)(uint64)arg;
  results[id] = deep(20) + id * 1000;   // deep(20) = 210
}

// --- mutex ---------------------------------------------------------------

struct mutex mu;
int counter;

// Read-yield-write: without the mutex, other threads see the old value.
void
adder(void *arg)
{
  int i, v, locked = (int)(uint64)arg;
  for(i = 0; i < 50; i++){
    if(locked)
      mutex_lock(&mu);
    v = counter;
    thread_yield();
    counter = v + 1;
    if(locked)
      mutex_unlock(&mu);
    thread_yield();
  }
}

// --- misc ----------------------------------------------------------------

int ran;

void
setflag(void *arg)
{
  ran = (int)(uint64)arg;
}

void
exiter(void *arg)
{
  ran = 1;
  thread_exit();
  ran = 2;   // never reached
}

void
idle(void *arg)
{
}

int
main(void)
{
  int i, t[8], ok;

  thread_init();
  check("main is thread 0", thread_self() == 0);
  check("yield with nobody else returns at once", (thread_yield(), 1));

  // New threads wait for a yield; fn's return value ends the thread.
  ran = 0;
  t[1] = thread_create(setflag, (void *)42);
  check("create returns id 1", t[1] == 1);
  check("new thread has not run yet", ran == 0);
  thread_yield();
  check("it runs after a yield, with its argument", ran == 42);
  check("join after it returned gives 0", thread_join(t[1]) == 0);
  check("join again gives -1 (slot freed)", thread_join(t[1]) == -1);
  check("join self gives -1", thread_join(0) == -1);
  check("join bad id gives -1", thread_join(9) == -1 && thread_join(-1) == -1);
  check("join unused slot gives -1", thread_join(5) == -1);

  // thread_exit() from inside a thread.
  ran = 0;
  t[1] = thread_create(exiter, 0);
  thread_join(t[1]);
  check("thread_exit stops the thread", ran == 1);

  // Round-robin in id order, starting after the current thread.
  norder = 0;
  for(i = 1; i <= 3; i++)
    t[i] = thread_create(logger, 0);
  for(i = 1; i <= 3; i++)
    thread_join(t[i]);
  order[norder] = 0;
  printf("  run order: %s\n", order);
  check("yield order is 1 2 3, repeated", strcmp(order, "123123123") == 0);

  // At most 8 threads including main; slots are reused after join.
  ok = 1;
  for(i = 1; i <= 7; i++){
    t[i] = thread_create(idle, 0);
    if(t[i] != i)
      ok = 0;
  }
  check("ids 1..7 handed out", ok);
  check("8th create returns -1", thread_create(idle, 0) == -1);
  thread_join(t[4]);
  check("joined slot is reused", thread_create(idle, 0) == 4);
  for(i = 1; i <= 7; i++)
    thread_join(i);

  // Each thread has its own stack and keeps its registers.
  for(i = 1; i <= 7; i++)
    t[i] = thread_create(stacker, (void *)(uint64)i);
  for(i = 1; i <= 7; i++)
    thread_join(t[i]);
  ok = 1;
  for(i = 1; i <= 7; i++)
    if(results[i] != 210 + i * 1000)
      ok = 0;
  check("7 threads recursing at once keep separate stacks", ok);

  // Without a mutex, read-yield-write loses updates; with one it doesn't.
  counter = 0;
  for(i = 1; i <= 4; i++)
    t[i] = thread_create(adder, (void *)0);
  for(i = 1; i <= 4; i++)
    thread_join(t[i]);
  printf("  4 x 50 increments without mutex: counter = %d\n", counter);
  check("without the mutex, updates are lost", counter < 200);

  counter = 0;
  for(i = 1; i <= 4; i++)
    t[i] = thread_create(adder, (void *)1);
  for(i = 1; i <= 4; i++)
    thread_join(t[i]);
  printf("  4 x 50 increments with mutex:    counter = %d\n", counter);
  check("with the mutex, all 200 updates count", counter == 200);
  check("mutex is free afterwards", mu.locked == 0);

  if(failures == 0)
    printf("uthreadtest: OK\n");
  else
    printf("uthreadtest: %d FAILED\n", failures);
  exit(failures ? 1 : 0);
}
