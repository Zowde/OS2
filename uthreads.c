#include "uthreads.h"
#include "queue.h"
#include <sys/time.h>   // for setitimer
#include <string.h>
#include <signal.h>
#include <stdio.h>  // for fprintf, perror
#include <stdlib.h> // for exit

// Define a type for addresses.
typedef unsigned long address_t;

struct itimerval timer;
struct sigaction sa;
static thread_t threads[MAX_THREAD_NUM];
static char stacks[MAX_THREAD_NUM][STACK_SIZE]; // each entry represents the stack of a thread

static int running_thread = 0;  // tid of currently running thread
static int total_quantums = 0;
static int qc = 0; // quantum duration in microseconds
static sigset_t signal_set; // to mask signals

// Ready queue structure 
#define QUEUE_SIZE MAX_THREAD_NUM
static Queue ready_queue;

address_t translate_address(address_t addr);

void mask_timer_signal() {
    if (pthread_sigmask(SIG_BLOCK, &signal_set, NULL) == -1) {
        fprintf(stderr, "system error: masking failed\n");
        exit(1);
    }
}

void unmask_timer_signal() {
    if (pthread_sigmask(SIG_UNBLOCK, &signal_set, NULL) == -1) {
        fprintf(stderr, "system error: unmasking failed\n");
        exit(1);
    }
}

/* ===================================================================== */
/*              Internal Helper Functions and Structures                 */
/* ===================================================================== */


void timer_handler(int signum) {
    total_quantums++;
    threads[running_thread].quantums++;
    schedule_next();
}

void schedule_next() {

    mask_timer_signal();
    int current_tid = running_thread;
    // wake up sleeping threads whose sleep time expired
    for (int i = 1; i < MAX_THREAD_NUM; i++) {
        if (threads[i].state == THREAD_BLOCKED && threads[i].sleep_until <= total_quantums) {
            threads[i].state = THREAD_READY;
            queue_enqueue(&ready_queue, threads[i].tid);
        }
    }
    int next_tid = queue_dequeue(&ready_queue);

    if (next_tid == -1) {
        return;
    }
    if (threads[current_tid].state == THREAD_RUNNING) {
        threads[current_tid].state = THREAD_READY;
        queue_enqueue(&ready_queue, current_tid);
    }


    

    threads[next_tid].state = THREAD_RUNNING;
    threads[next_tid].quantums++;
    running_thread = next_tid;
    context_switch(&threads[current_tid], &threads[next_tid]);

    unmask_timer_signal();
}

void context_switch(thread_t *current, thread_t *next) {
    if(sigsetjmp(current->env,0) == 0) {
                siglongjmp(next->env , 0);
    }
    // No need to unmask here; signals get unmasked after switching back
}

void setup_thread(int tid, char *stack, thread_entry_point entry_point) {
    mask_timer_signal();

    address_t sp = (address_t)(stack + STACK_SIZE - sizeof(address_t));
    address_t pc = (address_t)entry_point;

    if (sigsetjmp(threads[tid].env, 1) == 0) {
        // jmpbuf fields 6 and 7 are usually rsp and rip on x86_64, but platform dependent
        threads[tid].env->__jmpbuf[6] = translate_address(sp);
        threads[tid].env->__jmpbuf[7] = translate_address(pc);
        sigemptyset(&threads[tid].env->__saved_mask);
    }

    unmask_timer_signal();
}

address_t translate_address(address_t addr) {
    address_t ret;
    asm volatile (
        "xor %%fs:0x30, %0\n"
        "rol $0x11, %0\n"
        : "=g"(ret)
        : "0"(addr)
    );
    return ret;
}

/********************************************************************************************* */

int uthread_init(int quantum_usecs) {
    if (quantum_usecs <= 0) {
        fprintf(stderr, "uthread_init: quantum_usecs must be positive\n");
        return -1;
    }

    queue_init(&ready_queue);
    sigemptyset(&signal_set);
    sigaddset(&signal_set, SIGVTALRM);

    for (int i = 1; i < MAX_THREAD_NUM; i++) {
        threads[i].tid = i;
        threads[i].state = THREAD_UNUSED;
        threads[i].quantums = 0;
        threads[i].sleep_until = 0;
        threads[i].entry = NULL;
    }

    threads[0].tid = 0;
    threads[0].state = THREAD_RUNNING;
    threads[0].quantums = 0;
    threads[0].sleep_until = 0;
    threads[0].entry = NULL;

    running_thread = 0;
    qc = quantum_usecs;
    total_quantums = 1;
    sa.sa_handler = timer_handler;
    sa.sa_flags = 0;
    sigemptyset(&sa.sa_mask);
    sigaddset(&sa.sa_mask, SIGVTALRM); // block SIGVTALRM during handler

    if (sigaction(SIGVTALRM, &sa, NULL) == -1) {
        perror("sigaction error");
        return -1;
    }

     timer.it_value.tv_sec =0;  // Initial expiration in seconds
     timer.it_value.tv_usec= quantum_usecs%1000000;// Initial expiration in microseconds
     timer.it_interval.tv_sec = 0; // Subsequent intervals in seconds
     timer.it_interval.tv_usec = quantum_usecs%1000000; // Subsequent intervals in microseconds

 // Start the virtual timer ( ITIMER_VIRTUAL counts CPU time used by the
     if ( setitimer ( ITIMER_VIRTUAL , &timer , NULL ) == -1) {
      perror (" setitimer ") ;
      return 1;
     }

    return 0;
}

int uthread_spawn(thread_entry_point entry_point) {
    mask_timer_signal();

    if (entry_point == NULL) {
        fprintf(stderr, "uthread_spawn: entry_point is NULL\n");
        unmask_timer_signal();
        return -1;
    }

    int tid = -1;
    for (int i = 0; i < MAX_THREAD_NUM; i++) {
        if (threads[i].state == THREAD_UNUSED) {
            tid = i;
            break;
        }
    }

    if (tid == -1) {
        fprintf(stderr, "uthread_spawn: no available thread slots\n");
        unmask_timer_signal();
        return -1;
    }

    threads[tid].tid = tid;
    threads[tid].state = THREAD_READY;
    threads[tid].entry = entry_point;
    threads[tid].quantums = 0;
    threads[tid].sleep_until = 0;

    setup_thread(tid, stacks[tid], entry_point);
    queue_enqueue(&ready_queue, tid);

    unmask_timer_signal();
    return tid;
}

int uthread_terminate(int tid) {
    mask_timer_signal();

    if (tid < 0 || tid >= MAX_THREAD_NUM) {
        fprintf(stderr, "uthread_terminate: invalid tid %d\n", tid);
        unmask_timer_signal();
        return -1;
    }

    thread_t *t = &threads[tid];

    if (t->state == THREAD_UNUSED || t->state == THREAD_TERMINATED) {
        fprintf(stderr, "uthread_terminate: thread %d is not active\n", tid);
        unmask_timer_signal();
        return -1;
    }

    if (tid == 0) {
        // terminate all other threads
        for (int i = 0; i < MAX_THREAD_NUM; i++) {
            if (threads[i].state != THREAD_UNUSED && threads[i].state != THREAD_TERMINATED) {
                threads[i].state = THREAD_TERMINATED;
                queue_remove(&ready_queue, i);
            }
        }
        exit(0);  // terminate entire process
    }

    queue_remove(&ready_queue, tid);
    t->state = THREAD_TERMINATED;

    if (tid == running_thread) {
        schedule_next(); // will not return
    }

    unmask_timer_signal();
    return 0;
}

int uthread_block(int tid) {
    mask_timer_signal();

    if (tid <= 0 || tid >= MAX_THREAD_NUM || threads[tid].state == THREAD_UNUSED || tid == -1) {
        fprintf(stderr, "uthread_block:It is an error to block a thread that does not exist or to block the main thread (tid == 0)");
        unmask_timer_signal();
        return -1;
    }

    if (threads[tid].state == THREAD_BLOCKED) {
        unmask_timer_signal();
        return -1; // already blocked
    }

    if (tid == running_thread) {
        threads[tid].state = THREAD_BLOCKED;
        queue_remove(&ready_queue, tid);
        total_quantums++;
        schedule_next();
        // never returns here
    } else {
        threads[tid].state = THREAD_BLOCKED;
        queue_remove(&ready_queue, tid);
    }

    unmask_timer_signal();
    return 0;
}

int uthread_resume(int tid) {
    mask_timer_signal();

    if (tid < 0 || tid >= MAX_THREAD_NUM) {
        
        fprintf(stderr, "uthread_resume : No thread with the given tid exists ");
        unmask_timer_signal();
        return -1;
    }
    if(threads[tid].state == THREAD_BLOCKED){
    threads[tid].state = THREAD_READY;
    queue_enqueue(&ready_queue, tid);
    }
    unmask_timer_signal();
    return 0;
}

int uthread_sleep(int num_quantums) {
    mask_timer_signal();

    if (num_quantums <= 0) {
        fprintf(stderr, "uthread_sleep: num_quantums must be positive\n");
        unmask_timer_signal();
        return -1;
    }

    int tid = running_thread;

    if (tid == 0) {
        fprintf(stderr, "uthread_sleep: main thread cannot sleep\n");
        unmask_timer_signal();
        return -1;
    }

    queue_remove(&ready_queue, tid);
    threads[tid].state = THREAD_BLOCKED;
    threads[tid].sleep_until = total_quantums + num_quantums;

    schedule_next(); // does not return

    // unreachable
    unmask_timer_signal();
    return 0;
}

int uthread_get_tid() {
    return running_thread;
}

int uthread_get_total_quantums() {
    return total_quantums;
}

int uthread_get_quantums(int tid) {
    if (tid < 0 || tid >= MAX_THREAD_NUM || threads[tid].state == THREAD_UNUSED) {
        return -1;
    }
    return threads[tid].quantums;
}
