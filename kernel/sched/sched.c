#include <kernel/kernel.h>
#define PX_SUCCESS 0
struct sched_node {
    struct thread *thread;
    struct sched_node *left;        
    struct sched_node *right;
    struct sched_node *wprev;       
    struct sched_node *wnext;
    uint32_t rank;                  
};
_Static_assert(sizeof(struct sched_node) <= 64, "thread.c reserves 64 bytes of scheduler data");
struct run_queue {
    struct sched_node *ready;       
    struct sched_node *waiting;     
    uint32_t ready_count;
    uint32_t waiting_count;
};
struct prcb {
    struct spinlock lock;
    struct run_queue rq;
    struct thread *running;         
    struct thread *idle;            
    struct thread *zombie;          
    uint64_t cr3;                   
    bool online;
};
static struct prcb prcbs[MAX_CPUS];
static uint64_t weights[NICE_MAX - NICE_MIN + 1];
static volatile uint64_t tick_count;
static bool sched_ready;
static inline struct sched_node *node_of(struct thread *t)
{
    struct sched_node *n = thread_sched_data(t);
    n->thread = t;
    return n;
}
static uint64_t ipow(uint64_t base, unsigned int exp)
{
    uint64_t r = 1;
    while (exp--)
        r *= base;
    return r;
}
static void compute_weights(void)
{
    for (int nice = NICE_MIN; nice <= NICE_MAX; nice++) {
        unsigned int e = (unsigned int)(nice < 0 ? -nice : nice);
        uint64_t w;
        if (nice == 0)
            w = NICE_0_WEIGHT;
        else if (nice < 0)
            w = NICE_0_WEIGHT * ipow(5, e) / ipow(4, e);
        else
            w = NICE_0_WEIGHT * ipow(4, e) / ipow(5, e);
        weights[nice - NICE_MIN] = w ? w : 1;
    }
}
static uint64_t weight_of(const struct thread *t)
{
    int nice = thread_niceness(t);
    if (nice < NICE_MIN)
        nice = NICE_MIN;
    if (nice > NICE_MAX)
        nice = NICE_MAX;
    return weights[nice - NICE_MIN];
}
static inline uint32_t rank_of(const struct sched_node *n)
{
    return n ? n->rank : 0;
}
static bool node_before(const struct sched_node *a, const struct sched_node *b)
{
    uint64_t va = thread_vruntime(a->thread);
    uint64_t vb = thread_vruntime(b->thread);
    if (va != vb)
        return va < vb;
    return thread_id(a->thread) < thread_id(b->thread);
}
static struct sched_node *heap_merge(struct sched_node *a, struct sched_node *b)
{
    if (!a)
        return b;
    if (!b)
        return a;
    if (node_before(b, a)) {
        struct sched_node *tmp = a;
        a = b;
        b = tmp;
    }
    a->right = heap_merge(a->right, b);
    if (rank_of(a->left) < rank_of(a->right)) {
        struct sched_node *tmp = a->left;
        a->left = a->right;
        a->right = tmp;
    }
    a->rank = rank_of(a->right) + 1;
    return a;
}
static void rq_push_ready(struct run_queue *rq, struct thread *t)
{
    struct sched_node *n = node_of(t);
    n->left = n->right = NULL;
    n->wprev = n->wnext = NULL;
    n->rank = 1;
    rq->ready = heap_merge(rq->ready, n);
    rq->ready_count++;
}
static bool rq_enqueue(struct run_queue *rq, struct thread *t)
{
    if (!thread_try_queue(t))
        return false;               
    rq_push_ready(rq, t);
    return true;
}
static bool rq_enqueue_new(struct run_queue *rq, struct thread *t)
{
    if (!thread_try_queue(t))
        return false;
    thread_set_vruntime(t, rq->ready ? thread_vruntime(rq->ready->thread) : 0);
    rq_push_ready(rq, t);
    return true;
}
static bool rq_enqueue_waiting(struct run_queue *rq, struct thread *t)
{
    if (!thread_try_queue(t))
        return false;
    struct sched_node *n = node_of(t);
    n->wprev = NULL;
    n->wnext = rq->waiting;
    if (rq->waiting)
        rq->waiting->wprev = n;
    rq->waiting = n;
    rq->waiting_count++;
    return true;
}
static void waiting_unlink(struct run_queue *rq, struct sched_node *n)
{
    if (n->wprev)
        n->wprev->wnext = n->wnext;
    else
        rq->waiting = n->wnext;
    if (n->wnext)
        n->wnext->wprev = n->wprev;
    n->wprev = n->wnext = NULL;
    rq->waiting_count--;
}
static inline void dead_push(struct sched_node **dead, struct sched_node *n)
{
    n->wprev = NULL;
    n->wnext = *dead;
    *dead = n;
}
static void rq_wake_waiters(struct run_queue *rq, uint64_t now, struct sched_node **dead)
{
    struct sched_node *n = rq->waiting;
    while (n) {
        struct sched_node *next = n->wnext;
        struct thread *t = n->thread;
        uint32_t st = thread_get_state(t);
        bool dying = st == THREAD_TERMINATING || st == THREAD_TERMINATED;
        if (dying || thread_wait_poll(t, now)) {
            waiting_unlink(rq, n);
            if (dying) {
                thread_set_state(t, THREAD_TERMINATED);
                thread_unqueue(t);
                dead_push(dead, n);
            } else {
                thread_set_state(t, THREAD_READY);
                rq_push_ready(rq, t);   
            }
        }
        n = next;
    }
}
static struct thread *rq_pop(struct run_queue *rq, struct sched_node **dead)
{
    while (rq->ready) {
        struct sched_node *n = rq->ready;
        struct thread *t = n->thread;
        rq->ready = heap_merge(n->left, n->right);
        rq->ready_count--;
        n->left = n->right = NULL;
        thread_unqueue(t);
        uint32_t st = thread_get_state(t);
        if (st == THREAD_TERMINATING || st == THREAD_TERMINATED) {
            thread_set_state(t, THREAD_TERMINATED);
            dead_push(dead, n);
            continue;
        }
        return t;
    }
    return NULL;
}
static void release_dead(struct sched_node *dead)
{
    while (dead) {
        struct sched_node *next = dead->wnext;
        kobject_put((struct kobject *)dead->thread);
        dead = next;
    }
}
static void schedule(struct intr_frame *frame)
{
    uint32_t cpu = smp_current_cpu();
    struct prcb *p = &prcbs[cpu];
    if (!p->online)
        return;
    struct sched_node *dead = NULL;
    struct thread *drop = NULL;
    struct thread *old_zombie;
    struct thread *next;
    uint64_t flags = spinlock_lock(&p->lock);
    old_zombie = p->zombie;
    p->zombie = NULL;
    uint64_t now = sched_now_ns();
    rq_wake_waiters(&p->rq, now, &dead);
    for (;;) {
        next = rq_pop(&p->rq, &dead);
        if (!next || thread_cas_state(next, THREAD_READY, THREAD_RUNNING))
            break;
        thread_set_state(next, THREAD_TERMINATED);
        dead_push(&dead, node_of(next));
    }
    struct thread *running = p->running;
    if (!next) {
        if (running == p->idle && running)
            goto out;                           
        if (running) {
            uint32_t st = thread_get_state(running);
            if (st == THREAD_RUNNING || st == THREAD_READY) {
                thread_cas_state(running, THREAD_READY, THREAD_RUNNING);
                goto out;
            }
        }
        next = p->idle;
        if (!next)
            goto out;
        thread_set_state(next, THREAD_RUNNING);
    }
    if (running) {
        if (!thread_take_ctx_dirty(running))
            *thread_context(running) = *frame;
        if (running != p->idle) {
            uint64_t last = thread_last_scheduled(running);
            uint64_t ran = now > last ? now - last : 0;
            thread_add_vruntime(running, ran * NICE_0_WEIGHT / weight_of(running));
            thread_cas_state(running, THREAD_RUNNING, THREAD_READY);   
            switch (thread_get_state(running)) {
            case THREAD_READY:
                if (!rq_enqueue(&p->rq, running))
                    drop = running;
                break;
            case THREAD_WAITING:
                if (!rq_enqueue_waiting(&p->rq, running))
                    drop = running;
                break;
            default:                            
                thread_set_state(running, THREAD_TERMINATED);
                p->zombie = running;
                break;
            }
        }
    }
    thread_set_last_scheduled(next, now);
    p->running = next;
    *frame = *thread_context(next);
    uint64_t cr3 = address_space_pml4_phys(process_address_space(thread_process(next)));
    if (cr3 != p->cr3) {
        write_cr3(cr3);
        p->cr3 = cr3;
    }
    uint64_t stack_top = thread_kernel_stack_top(next);
    struct percpu *pc = this_cpu();
    pc->kernel_rsp = stack_top;                 
    pc->current_thread = (uint64_t)(uintptr_t)next;
    gdt_set_rsp0(cpu, stack_top);               
out:
    spinlock_unlock(&p->lock, flags);
    release_dead(dead);
    if (old_zombie)
        kobject_put((struct kobject *)old_zombie);
    if (drop)
        kobject_put((struct kobject *)drop);
}
static void sched_timer_handler(struct intr_frame *frame, void *ctx)
{
    (void)ctx;
    if (smp_current_cpu() == 0)
        __atomic_add_fetch(&tick_count, 1, __ATOMIC_RELAXED);
    schedule(frame);
}
static void sched_yield_handler(struct intr_frame *frame, void *ctx)
{
    (void)ctx;
    schedule(frame);
}
struct thread *sched_current_thread(void)
{
    if (!sched_ready)
        return NULL;
    return (struct thread *)(uintptr_t)this_cpu()->current_thread;
}
uint64_t sched_ticks(void)
{
    return __atomic_load_n(&tick_count, __ATOMIC_RELAXED);
}
uint64_t sched_now_ns(void)
{
    if (hpet_present())
        return hpet_ns();
    return sched_ticks() * SCHED_TICK_NS;
}
void sched_enqueue_thread(struct thread *t)
{
    struct prcb *best = NULL;
    uint32_t best_load = UINT32_MAX;
    for (uint32_t cpu = 0; cpu < MAX_CPUS; cpu++) {
        struct prcb *p = &prcbs[cpu];
        if (!p->online)
            continue;
        uint64_t flags = spinlock_lock(&p->lock);
        uint32_t load = p->rq.ready_count + p->rq.waiting_count
                      + ((p->running && p->running != p->idle) ? 1 : 0);
        spinlock_unlock(&p->lock, flags);
        if (load < best_load) {
            best_load = load;
            best = p;
        }
    }
    if (!best)
        kpanic("sched_enqueue_thread: no CPU is online");
    kobject_get((struct kobject *)t);           
    uint64_t flags = spinlock_lock(&best->lock);
    bool queued = rq_enqueue_new(&best->rq, t);
    spinlock_unlock(&best->lock, flags);
    if (!queued)
        kobject_put((struct kobject *)t);       
}
void yield_execution(void)
{
    struct thread *t = sched_current_thread();
    if (!t)
        return;                                 
    thread_cas_state(t, THREAD_RUNNING, THREAD_READY);
    while (thread_get_state(t) != THREAD_RUNNING)
        __asm__ volatile("int %0" : : "i"(VEC_YIELD) : "memory");
}
void sched_init_cpu(uint32_t cpu)
{
    if (cpu >= MAX_CPUS)
        kpanic("sched_init_cpu: cpu index %u out of range", cpu);
    struct prcb *p = &prcbs[cpu];
    if (p->online)
        return;
    struct thread *idle = thread_new_kernel(idle_thread, NULL, process_kernel());
    if (!idle)
        kpanic("sched: cannot create the idle thread of CPU %u", cpu);
    p->idle = idle;                             
    p->cr3 = read_cr3();
    p->online = true;
}
void sched_init(void)
{
    if (sched_ready)
        return;
    compute_weights();
    phys_init();
    slab_init();
    virt_init();
    fault_init();
    process_init();
    sched_init_cpu(0);
    struct thread *init = thread_new_kernel((void (*)(void *))init_thread, NULL, process_kernel());
    if (!init)
        kpanic("sched: cannot create the init thread");
    sched_enqueue_thread(init);
    kobject_put((struct kobject *)init);        
    intr_unregister(VEC_TIMER);                 
    if (intr_register(VEC_TIMER, sched_timer_handler, NULL) != 0)
        kpanic("sched: timer vector 0x%x is taken", VEC_TIMER);
    if (intr_register(VEC_YIELD, sched_yield_handler, NULL) != 0)
        kpanic("sched: yield vector 0x%x is taken", VEC_YIELD);
    sched_ready = true;
    klog("sched: ready, %u Hz tick, fair scheduling with nice weights %lu..%lu\n", SCHED_HZ,
         weights[NICE_MAX - NICE_MIN], weights[0]);
}
