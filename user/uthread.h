// User-level thread library (user/uthread.c, user/uthread_switch.S).
// Threads are cooperative: they switch only inside thread_yield(),
// thread_exit(), thread_join() and mutex_lock().

struct mutex {
  int locked;
};

void thread_init(void);
int  thread_create(void (*fn)(void *), void *arg);
void thread_yield(void);
void thread_exit(void) __attribute__((noreturn));
int  thread_join(int tid);
int  thread_self(void);

void mutex_lock(struct mutex *m);
void mutex_unlock(struct mutex *m);
