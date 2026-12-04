/** @file   syscall_thread.c
 *
 *  @brief  
 *
 *  @date   
 *
 *  @author 
 */

#include <stdint.h>
#include <systick.h>
#include <syscall.h>
#include "syscall_thread.h"
#include "syscall_mutex.h"
#include <arm.h>

#include <printk.h>

/** @brief      Initial XPSR value, all 0s except thumb bit. */
#define XPSR_INIT 0x1000000

/** @brief Interrupt return code to user mode using PSP.*/
#define LR_RETURN_TO_USER_PSP 0xFFFFFFFD
/** @brief Interrupt return code to kernel mode using MSP.*/
#define LR_RETURN_TO_KERNEL_MSP 0xFFFFFFF1

#define PRIO 15
#define IDLE_PRIORITY 14
#define MAX_THREADS 14

#define MAX_MUTEXES 32
#define NOT_LOCKED 0xFFFFFFFF

typedef enum {UNINIT, RUNNABLE, RUNNING, WAITING, BLOCKED} thread_state_t;


/**
 * @brief      Heap high and low pointers.
 */
//@{
extern char
  __thread_u_stacks_low,
  __thread_u_stacks_top,
  __thread_k_stacks_low,
  __thread_k_stacks_top;
//@}

/**
 * @brief      Precalculated values for UB test.
 */
float ub_table[] = {
  0.000, 1.000, .8284, .7798, .7568,
  .7435, .7348, .7286, .7241, .7205,
  .7177, .7155, .7136, .7119, .7106,
  .7094, .7083, .7075, .7066, .7059,
  .7052, .7047, .7042, .7037, .7033,
  .7028, .7025, .7021, .7018, .7015,
  .7012, .7009
};

typedef struct {
  void *msp; // saved kernel stack pointer, to find thread context
  uint32_t prio; // priority (index in tcbs)
  uint32_t C; // thread tick budget
  uint32_t T; // thread period
  uint32_t period_state; // when current period started
  uint32_t time_used; // ticks used in the period, compared to C
  uint32_t total_time; // lifetime ticks
  int svc_status; // if swapped in between SVC
  thread_state_t state; // check syscall_thread.h enum
  uint32_t eff_prio;     // prio it runs at rn, goes up to ceiling when it locks (HLP)
  uint32_t mutexes_held; // bit i set = holding mutex i
} tcb_t;

static tcb_t tcbs[MAX_THREADS + 2]; // append slot at the end for idle thread
static uint32_t num_slots;
// static uint32_t max_threads;
static uint32_t live_threads;
static uint32_t stack_bytes;
static float utilization; // for UB test
static tcb_t *idle_tcb = &tcbs[IDLE_PRIORITY];
static tcb_t *default_tcb = &tcbs[PRIO];
static tcb_t *cur; // thread running right now

static kmutex_t mutexes[MAX_MUTEXES];
static uint32_t mutex_limit; // max_mutexes from thread_init
static uint32_t num_mutexes; // how many alr handed out

extern void idle_default(void);
extern void thread_kill(void);

/**
 * @struct user_stack_frame
 *
 * @brief  Stack frame upon exception.
 */
typedef struct {
  uint32_t r0;   /** @brief Register value for r0 */
  uint32_t r1;   /** @brief Register value for r1 */
  uint32_t r2;   /** @brief Register value for r2 */
  uint32_t r3;   /** @brief Register value for r3 */
  uint32_t r12;  /** @brief Register value for r12 */
  uint32_t lr;   /** @brief Register value for lr*/
  uint32_t pc;   /** @brief Register value for pc */
  uint32_t xPSR; /** @brief Register value for xPSR */
} interrupt_stack_frame;

// context for the first switch to the thread
// this is because brand new thread has no saved context

static void pendsv_context(tcb_t *t, uint32_t slot, void *fn, void *arg) {
  uint32_t u_top = (uint32_t)&__thread_u_stacks_top - slot *stack_bytes;
  uint32_t k_top = (uint32_t)&__thread_k_stacks_top - slot * stack_bytes;

  //user stack
  interrupt_stack_frame *f = (interrupt_stack_frame *)u_top - 1;
  f->r0 = (uint32_t)arg;
  f->r1 = 0;
  f->r2 = 0;
  f->r3 = 0;
  f->r12 = 0;
  f->lr = (uint32_t)thread_kill;
  f->pc = (uint32_t)fn & ~1u;
  f->xPSR = XPSR_INIT;

  // kernel stack
  uint32_t *k = (uint32_t *)k_top - 10;
  k[0] = (uint32_t)f;
  for (int i = 1; i <= 8; i++) k[i] = 0;
  k[9] = LR_RETURN_TO_USER_PSP;

  t->msp = k;
  t->svc_status = 0;
}

void *pendsv_c_handler(void *context_ptr){
  cur->msp = context_ptr;
  cur->svc_status = get_svc_status();
  if (cur->state == RUNNING) cur->state = RUNNABLE;

  // highest priority runnable thread, going by eff_prio now bc of HLP
  tcb_t *next = idle_tcb;
  if (live_threads == 0) {
    next = default_tcb;
    // user idle function 
  } else {
    tcb_t *best = NULL;
    for (uint32_t i = 0; i < num_slots; i++) {
      tcb_t *t = &tcbs[i];
      if (t->state != RUNNABLE) continue;
      // on a tie the one holding a mutex wins
      // otherwise thread could jump ceiling

      // the thread with lower eff_prio runs, the other is runnable until
      // the first one waits or blocks or out of budget
      if (best == NULL || t->eff_prio < best->eff_prio ||
          (t->eff_prio == best->eff_prio && t->mutexes_held && !best->mutexes_held)) {
        best = t;
      }
    }
    if (best != NULL) next = best;
  }
  next->state = RUNNING;
  cur = next;
  set_svc_status(cur->svc_status);
  return cur->msp;
}


// recompute prio = min of its own prio and the ceilings of everything it holds
static void update_eff_prio(tcb_t *t) {
  uint32_t p = t->prio;
  for (uint32_t i = 0; i < num_mutexes; i++) {
    if ((t->mutexes_held & (1u << i)) && mutexes[i].prio_ceil < p) {
      p = mutexes[i].prio_ceil;
    }
  }
  t->eff_prio = p;
}

// highest (lowest number) ceiling of mutexes locked by anyone other than me
static uint32_t others_ceiling(uint32_t me) {
  uint32_t c = PRIO + 1; // nothing locked = nobody in da way
  for (uint32_t i = 0; i < num_mutexes; i++) {
    if (mutexes[i].locked_by != NOT_LOCKED && mutexes[i].locked_by != me &&
        mutexes[i].prio_ceil < c) {
      c = mutexes[i].prio_ceil;
    }
  }
  return c;
}


// scheduler_tick (called by systick_c_handler)
// changes tick to running thread, enforces C (each thread's tick budget),
// starts new periods if thread's T has passed
// pends pendsv
void scheduler_tick(void) {
  uint32_t now = systick_get_sys_time();

  // charge the tick to the thread systick interrupted
  cur->total_time++;
  if (cur != idle_tcb && cur != default_tcb) {
    cur->time_used++;
    if (cur->time_used >= cur->C) {
      if (cur->mutexes_held) {
        printk("warning: thread %d ran out of C while holding a mutex\n", (int)cur->prio);
      }
      cur->state = WAITING;
    }
  }

  // check if threads are in a new period
  for (uint32_t i = 0; i < num_slots; i++) {
    tcb_t *t = &tcbs[i];
    if (t->state == UNINIT) continue;
    // scheduler can never pick up thread so systick skips it
    if (now >= t->period_state + t->T) {
      t->period_state += t->T;
      t->time_used = 0;
      if (t->state == WAITING) t->state = RUNNABLE;
    }
  }

  // pensv chooses which thread runs next
  // context switch based on highest priorty ready thread is always running
  // changes when new period starts or when thread waits/blocks/unlocks/uses budget
  pend_pendsv();

}

int sys_thread_is_idle(void) {
  return cur == idle_tcb;
}


int sys_thread_init(
  uint32_t max_threads,
  uint32_t stack_size,
  void *idle_fn,
  uint32_t max_mutexes
){
  if (max_threads == 0 || max_threads > MAX_THREADS || stack_size == 0) return -1;
  if (max_mutexes > MAX_MUTEXES) return -1;


  uint32_t bytes = 32;
  while (bytes < stack_size * 4) bytes <<= 1;

  uint32_t region = (uint32_t)&__thread_u_stacks_top - (uint32_t)&__thread_u_stacks_low;
  if ((max_threads + 1) *bytes > region) return -1;

  num_slots = max_threads;
  stack_bytes = bytes;
  live_threads = 0;
  utilization = 0;
  for (uint32_t i = 0; i<= PRIO; i++) {
    tcbs[i] = (tcb_t){ .state = UNINIT, .prio = i, .eff_prio = i };
  }

  // all mutexes start free
  mutex_limit = max_mutexes;
  num_mutexes = 0;
  for (uint32_t i = 0; i < MAX_MUTEXES; i++) {
    mutexes[i] = (kmutex_t){ .locked_by = NOT_LOCKED, .prio_ceil = 0, .index = i };
  }

  // null idle function means use default
  void *fn = (idle_fn == NULL) ? (void *)idle_default : idle_fn;
  pendsv_context(idle_tcb, max_threads, fn, NULL);
  idle_tcb->prio = IDLE_PRIORITY;
  idle_tcb->state = RUNNABLE;

  // main's context gets saved here by first pendsv
  default_tcb->prio = PRIO;
  return 0;
}

// add new thread's C/T to current total and compares
// it to the bound for n+1 threads
// ub depends on the set of threads and their C and T
int sys_thread_create(
  void *fn,
  uint32_t prio,
  uint32_t C,
  uint32_t T,
  void *vargp
){
  if (prio >= num_slots || tcbs[prio].state != UNINIT) return -1;
  if (C == 0 || T == 0 || C > T) return -1;

  float u = utilization + (float)C / T;
  if (u > ub_table[live_threads + 1]) return -1;
  // if ub test fails we return -1 before touching the state
  // if passed we commit the new utilization and count

  tcb_t *t = &tcbs[prio];
  pendsv_context(t, prio, fn, vargp);
  t->prio = prio;
  t->eff_prio = prio;
  t->mutexes_held = 0;
  t->C = C;
  t->T = T;
  t->period_state = systick_get_sys_time();
  t->time_used = 0;
  t->total_time = 0;
  t->state = RUNNABLE;

  utilization = u;
  live_threads++;
  return 0;
}

// the first 
int sys_scheduler_start( uint32_t frequency ){
  if (frequency == 0) return -1;
  cur = default_tcb;
  cur->state = RUNNING;
  systick_start_scheduler(frequency);
  pend_pendsv(); // check if we need to switch to a runnable thread
  return 0;
}

uint32_t sys_get_priority(){
  return cur->eff_prio;
}


// gets time passed since scheduler started in terms of ticks
// kernel and scheduler already has a tick counter
uint32_t sys_get_time(){
  return systick_get_sys_time();
}

uint32_t sys_thread_time(){
  return cur->total_time;
}

void sys_thread_kill(){
  // main cannot kill itself
  if (cur == default_tcb) {
    sys_exit(-1);
  }

  // dying with mutex would leave it locked forever, abort
  if (cur->mutexes_held) {
    printk("thread %d died holding a mutex, aborting\n", (int)cur->prio);
    sys_exit(-1);
  }

  cur->state = UNINIT;
  live_threads--;
  utilization -= (float)cur->C / cur->T;
  // killing the thread subtracts its share in ub test

  // no threads left, let pendsv return to main
  if (live_threads == 0) {
    systick_stop_scheduler();
  }
  pend_pendsv();
}

void sys_wait_until_next_period(){
  if (cur == idle_tcb) return;
  if (cur->mutexes_held) {
    printk("warning: thread %d is waiting while holding a mutex\n", (int)cur->prio);
  }
  cur->state = WAITING;
  pend_pendsv();
}

kmutex_t *sys_mutex_init( uint32_t max_prio ) {
  // out of mutexes
  if (num_mutexes >= mutex_limit) return NULL;

  kmutex_t *m = &mutexes[num_mutexes];
  m->locked_by = NOT_LOCKED;
  m->prio_ceil = max_prio; // not checking it here, lock does that
  m->index = num_mutexes;
  num_mutexes++;
  return m;
}

// pendsv used to take first runnable slot since index is priority but now
// we scan all slots for lowest eff_prio
// added blocked state

void sys_mutex_lock( kmutex_t *mutex ) {
  if (mutex == NULL || mutex->index >= num_mutexes) return;

  // idle and main aren't allowed to lock
  // if thread locks mutex already held it becomes blocked and pends pendsv
  if (cur == idle_tcb || cur == default_tcb) {
    printk("warning: idle/main thread can't lock mutexes\n");
    return;
  }

  uint32_t me = cur->prio;

  if (mutex->locked_by == me) {
    printk("warning: thread %d already has mutex %d\n", (int)me, (int)mutex->index);
    return;
  }

  // thread's prio is higher than the ceiling, so ceiling is wrong
  // kill it >:(
  if (cur->prio < mutex->prio_ceil) {
    printk("warning: thread %d prio is higher than mutex %d ceiling, killing it\n",
           (int)me, (int)mutex->index);
    sys_thread_kill();
    return;
  }

  // HLP rule: only lock if my prio is higher than every ceiling being held 
  while (mutex->locked_by != NOT_LOCKED || cur->eff_prio >= others_ceiling(me)) {
    cur->state = BLOCKED;
    pend_pendsv(); // pendsv beats svc so we get swapped out right here
  }

  mutex->locked_by = me;
  cur->mutexes_held |= (1u << mutex->index);

  // bump up to the ceiling right away
  update_eff_prio(cur);
}

void sys_mutex_unlock( kmutex_t *mutex ) {
  if (mutex == NULL || mutex->index >= num_mutexes) return;

  uint32_t me = cur->prio;

  // covers double unlock and unlocking someone else's mutex
  if (mutex->locked_by != me) {
    printk("warning: thread %d doesn't hold mutex %d\n", (int)me, (int)mutex->index);
    return;
  }

  mutex->locked_by = NOT_LOCKED;
  cur->mutexes_held &= ~(1u << mutex->index);

  // drop back down 
  update_eff_prio(cur);

  // anyone blocked gets to try again
  for (uint32_t i = 0; i < num_slots; i++) {
    if (tcbs[i].state == BLOCKED) tcbs[i].state = RUNNABLE;
  }

  pend_pendsv();
}
