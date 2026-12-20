#ifndef KERNEL_SCHED_H
#define KERNEL_SCHED_H
#include <kernel/types.h>
struct thread;
#define SCHED_HZ          100               
#define SCHED_TICK_NS     (1000000000ULL / SCHED_HZ)
#define NICE_MIN          (-20)
#define NICE_MAX          19
#define NICE_0_WEIGHT     1024              
void            sched_init(void);
void            sched_init_cpu(uint32_t cpu);
struct thread  *sched_current_thread(void);         
void            sched_enqueue_thread(struct thread *t);   
void            yield_execution(void);
uint64_t        sched_now_ns(void);                 
uint64_t        sched_ticks(void);                  
#endif 
