#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define PX_SUCCESS            0
#define PX_UNSUCCESSFUL      (-1)
#define PX_INVALID_RANGE     (-2)
#define PX_FAILED_TO_ALLOCATE (-3)
#define PX_TIMED_OUT         (-8)
#define PX_INVALID_ARGUMENTS (-6)
#define PX_BUFFER_TOO_SMALL  (-11)
#define KOBJ_THREAD   2
#define KOBJ_PROCESS  3
#define THREAD_READY        0
#define THREAD_RUNNING      1
#define THREAD_WAITING      2
#define THREAD_TERMINATING  3
#define THREAD_TERMINATED   4
#define MAX_WAIT_OBJECTS    64
#define WAIT_NO_DEADLINE    UINT64_MAX
#define SEL_KCODE   0x08
#define SEL_KDATA   0x10
#define SEL_UDATA   0x23
#define SEL_UCODE   0x2B
#define RFLAGS_IF   0x202ULL                
#define USER_RFLAGS_MASK 0xCD5ULL           
#define USER_TOP    0x0000800000000000ULL
struct kobject;
struct kobject_ops {
    void (*destroy)(struct kobject *obj);
    bool (*test)(struct kobject *obj);
};
struct kobject {
    uint32_t type;
    volatile uint32_t refcount;
    const struct kobject_ops *ops;
};
struct spinlock {
    volatile uint32_t locked;
};
struct intr_frame {                         
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t vector, error;
    uint64_t rip, cs, rflags, rsp, ss;
};
struct kernel_stack {                       
    uint64_t base;
    uint64_t size;
};
struct process;
struct thread;
struct handle_table;
extern uint64_t spinlock_lock(struct spinlock *l);
extern void spinlock_unlock(struct spinlock *l, uint64_t flags);
extern void kobject_init(struct kobject *o, uint32_t type, const struct kobject_ops *ops);
extern struct kobject *kobject_get(struct kobject *o);
extern void kobject_put(struct kobject *o);
extern bool kobject_test(struct kobject *o);
extern void *kzalloc(size_t size);
extern void kfree(void *ptr);
extern void *memset(void *dst, int c, size_t n);
extern void *memcpy(void *dst, const void *src, size_t n);
extern void sti(void);
extern void hlt(void);
extern bool kstack_alloc(struct kernel_stack *s);
extern uint64_t kstack_top(const struct kernel_stack *s);
extern void kstack_free(struct kernel_stack *s);
extern struct thread *sched_current_thread(void);
extern void sched_enqueue_thread(struct thread *t);
extern void yield_execution(void);
extern void process_add_thread(struct process *p, struct thread *t);
extern void process_remove_thread(struct process *p, struct thread *t);
extern struct handle_table *process_handle_table(struct process *p);
extern int64_t handle_table_insert(struct handle_table *t, struct kobject *obj);
extern int32_t handle_get_object_as(int64_t id, uint32_t type, struct kobject **out);
extern bool virt_user_range_ok(const void *ptr, size_t len, bool write);
struct wait_state {
    bool waiting_on_all;
    bool satisfied;                         
    int32_t signaled_index;                 
    uint32_t count;
    struct kobject *objects[MAX_WAIT_OBJECTS];   
    uint64_t deadline_ns;                   
};
struct thread {
    struct kobject obj;
    uint64_t id;
    struct spinlock lock;                   
    volatile uint32_t state;
    volatile uint32_t queued;               
    volatile uint32_t ctx_dirty;            
    int8_t niceness;
    uint64_t vruntime;
    uint64_t last_scheduled_at;
    struct intr_frame context;
    struct kernel_stack stack;
    struct wait_state wait;
    struct process *proc;                   
    uint64_t sched_blob[8];                 
};
static uint64_t next_thread_id = 1;
static void thread_destroy(struct kobject *obj)
{
    struct thread *t = (struct thread *)obj;
    for (uint32_t i = 0; i < t->wait.count; i++)
        kobject_put(t->wait.objects[i]);
    process_remove_thread(t->proc, t);
    kstack_free(&t->stack);
    kobject_put((struct kobject *)t->proc);
    kfree(t);
}
static bool thread_test(struct kobject *obj)
{
    return __atomic_load_n(&((struct thread *)obj)->state, __ATOMIC_ACQUIRE) == THREAD_TERMINATED;
}
static const struct kobject_ops thread_ops = { thread_destroy, thread_test };
static struct thread *thread_alloc(struct process *proc)
{
    struct thread *t = kzalloc(sizeof(*t));
    if (!t)
        return NULL;
    if (!kstack_alloc(&t->stack)) {
        kfree(t);
        return NULL;
    }
    kobject_init(&t->obj, KOBJ_THREAD, &thread_ops);
    t->id = __atomic_fetch_add(&next_thread_id, 1, __ATOMIC_SEQ_CST);
    t->state = THREAD_READY;
    t->proc = (struct process *)kobject_get((struct kobject *)proc);
    t->wait.deadline_ns = WAIT_NO_DEADLINE;
    process_add_thread(proc, t);
    return t;
}
struct thread *thread_new_kernel(void (*entry)(void *), void *arg, struct process *proc)
{
    struct thread *t = thread_alloc(proc);
    if (!t)
        return NULL;
    struct intr_frame *c = &t->context;
    c->rip = (uint64_t)entry;
    c->rsp = kstack_top(&t->stack) - 8;     
    c->rdi = (uint64_t)arg;
    c->rflags = RFLAGS_IF;
    c->cs = SEL_KCODE;
    c->ss = SEL_KDATA;
    return t;
}
struct thread *thread_new_user(uint64_t ip, uint64_t sp, uint64_t arg, struct process *proc)
{
    struct thread *t = thread_alloc(proc);
    if (!t)
        return NULL;
    struct intr_frame *c = &t->context;
    c->rip = ip;
    c->rsp = sp;
    c->rdi = arg;
    c->rflags = RFLAGS_IF;
    c->cs = SEL_UCODE;
    c->ss = SEL_UDATA;
    return t;
}
void idle_thread(void *arg)
{
    (void)arg;
    for (;;) {
        sti();
        hlt();
    }
}
uint64_t thread_id(const struct thread *t)
{
    return t->id;
}
struct process *thread_process(const struct thread *t)
{
    return t->proc;
}
uint32_t thread_get_state(struct thread *t)
{
    return __atomic_load_n(&t->state, __ATOMIC_ACQUIRE);
}
void thread_set_state(struct thread *t, uint32_t state)
{
    __atomic_store_n(&t->state, state, __ATOMIC_RELEASE);
}
bool thread_cas_state(struct thread *t, uint32_t from, uint32_t to)
{
    return __atomic_compare_exchange_n(&t->state, &from, to, false, __ATOMIC_ACQ_REL,
                                       __ATOMIC_ACQUIRE);
}
void thread_terminate(struct thread *t)
{
    if (!t)
        return;                         
    thread_set_state(t, THREAD_TERMINATED);
    if (t == sched_current_thread())
        yield_execution();
}
struct intr_frame *thread_context(struct thread *t)
{
    return &t->context;
}
bool thread_take_ctx_dirty(struct thread *t)
{
    return __atomic_exchange_n(&t->ctx_dirty, 0, __ATOMIC_ACQ_REL) != 0;
}
uint64_t thread_vruntime(const struct thread *t)
{
    return t->vruntime;
}
void thread_set_vruntime(struct thread *t, uint64_t v)
{
    t->vruntime = v;
}
void thread_add_vruntime(struct thread *t, uint64_t delta)
{
    t->vruntime += delta;
}
int8_t thread_niceness(const struct thread *t)
{
    return t->niceness;
}
uint64_t thread_last_scheduled(const struct thread *t)
{
    return t->last_scheduled_at;
}
void thread_set_last_scheduled(struct thread *t, uint64_t ns)
{
    t->last_scheduled_at = ns;
}
bool thread_try_queue(struct thread *t)
{
    uint32_t expected = 0;
    return __atomic_compare_exchange_n(&t->queued, &expected, 1, false, __ATOMIC_ACQ_REL,
                                       __ATOMIC_ACQUIRE);
}
void thread_unqueue(struct thread *t)
{
    __atomic_store_n(&t->queued, 0, __ATOMIC_RELEASE);
}
void *thread_sched_data(struct thread *t)
{
    return t->sched_blob;
}
uint64_t thread_kernel_stack_top(const struct thread *t)
{
    return kstack_top(&t->stack);
}
int32_t thread_wait_begin(struct thread *t, struct kobject *const *objs, uint32_t n, bool wait_all,
                          uint64_t deadline_ns)
{
    if (n == 0 || n > MAX_WAIT_OBJECTS)
        return PX_INVALID_ARGUMENTS;
    uint64_t flags = spinlock_lock(&t->lock);
    for (uint32_t i = 0; i < n; i++)
        t->wait.objects[i] = objs[i];
    t->wait.count = n;
    t->wait.waiting_on_all = wait_all;
    t->wait.deadline_ns = deadline_ns;
    t->wait.satisfied = false;
    t->wait.signaled_index = -1;
    spinlock_unlock(&t->lock, flags);
    return PX_SUCCESS;
}
void thread_wait_end(struct thread *t)
{
    struct kobject *objs[MAX_WAIT_OBJECTS];
    uint32_t n;
    uint64_t flags = spinlock_lock(&t->lock);
    n = t->wait.count;
    for (uint32_t i = 0; i < n; i++)
        objs[i] = t->wait.objects[i];
    t->wait.count = 0;
    t->wait.deadline_ns = WAIT_NO_DEADLINE;
    spinlock_unlock(&t->lock, flags);
    for (uint32_t i = 0; i < n; i++)
        kobject_put(objs[i]);
}
static int32_t test_objects_locked(struct thread *t)
{
    if (t->wait.count == 0)
        return -1;
    if (t->wait.waiting_on_all) {
        for (uint32_t i = 0; i < t->wait.count; i++) {
            if (!kobject_test(t->wait.objects[i]))
                return -1;
        }
        return 0;
    }
    for (uint32_t i = 0; i < t->wait.count; i++) {
        if (kobject_test(t->wait.objects[i]))
            return (int32_t)i;
    }
    return -1;
}
bool thread_wait_poll(struct thread *t, uint64_t now_ns)
{
    bool ready = false;
    uint64_t flags = spinlock_lock(&t->lock);
    int32_t idx = test_objects_locked(t);
    if (idx >= 0) {
        t->wait.satisfied = true;
        t->wait.signaled_index = idx;
        ready = true;
    } else if (t->wait.deadline_ns != WAIT_NO_DEADLINE && t->wait.deadline_ns <= now_ns) {
        t->wait.satisfied = false;
        t->wait.signaled_index = -1;
        ready = true;
    }
    spinlock_unlock(&t->lock, flags);
    return ready;
}
int32_t thread_wait_result(struct thread *t, int32_t *index)
{
    uint64_t flags = spinlock_lock(&t->lock);
    bool ok = t->wait.satisfied;
    int32_t idx = t->wait.signaled_index;
    spinlock_unlock(&t->lock, flags);
    if (index)
        *index = idx;
    return ok ? PX_SUCCESS : PX_TIMED_OUT;
}
struct px_context {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rsi, rdi, rbp, rdx, rcx, rbx, rax;
    uint64_t reserved, reserved1;
    uint64_t rip, cs, rflags, rsp, ss;
} __attribute__((packed));
static void context_to_user(const struct intr_frame *f, struct px_context *u)
{
    u->r15 = f->r15; u->r14 = f->r14; u->r13 = f->r13; u->r12 = f->r12;
    u->r11 = f->r11; u->r10 = f->r10; u->r9 = f->r9;   u->r8 = f->r8;
    u->rsi = f->rsi; u->rdi = f->rdi; u->rbp = f->rbp; u->rdx = f->rdx;
    u->rcx = f->rcx; u->rbx = f->rbx; u->rax = f->rax;
    u->reserved = f->vector;
    u->reserved1 = f->error;
    u->rip = f->rip; u->cs = f->cs; u->rflags = f->rflags; u->rsp = f->rsp; u->ss = f->ss;
}
static int32_t context_from_user(struct intr_frame *f, const struct px_context *u)
{
    if (u->rip >= USER_TOP || u->rsp >= USER_TOP)
        return PX_INVALID_ARGUMENTS;
    f->r15 = u->r15; f->r14 = u->r14; f->r13 = u->r13; f->r12 = u->r12;
    f->r11 = u->r11; f->r10 = u->r10; f->r9 = u->r9;   f->r8 = u->r8;
    f->rsi = u->rsi; f->rdi = u->rdi; f->rbp = u->rbp; f->rdx = u->rdx;
    f->rcx = u->rcx; f->rbx = u->rbx; f->rax = u->rax;
    f->vector = 0;
    f->error = 0;
    f->rip = u->rip;
    f->rsp = u->rsp;
    f->cs = SEL_UCODE;
    f->ss = SEL_UDATA;
    f->rflags = (u->rflags & USER_RFLAGS_MASK) | RFLAGS_IF;
    return PX_SUCCESS;
}
static int32_t publish_thread(struct thread *nt, int64_t *thread_handle)
{
    struct thread *cur = sched_current_thread();
    struct process *running_proc = cur->proc;
    kobject_get(&nt->obj);                      
    int64_t h = handle_table_insert(process_handle_table(running_proc), &nt->obj);
    if (h == 0) {
        kobject_put(&nt->obj);                  
        kobject_put(&nt->obj);                  
        return PX_FAILED_TO_ALLOCATE;
    }
    *thread_handle = h;
    sched_enqueue_thread(nt);                   
    kobject_put(&nt->obj);
    return PX_SUCCESS;
}
int32_t syscall_new_thread(int64_t process_handle, int64_t *thread_handle, uint64_t ip,
                           uint64_t sp, uint64_t arg)
{
    if (!thread_handle)
        return PX_BUFFER_TOO_SMALL;
    if (!virt_user_range_ok(thread_handle, sizeof(*thread_handle), true))
        return PX_INVALID_RANGE;
    if (!sched_current_thread())
        return PX_UNSUCCESSFUL;
    if (ip >= USER_TOP || sp >= USER_TOP)
        return PX_INVALID_ARGUMENTS;
    struct kobject *pobj;
    int32_t status = handle_get_object_as(process_handle, KOBJ_PROCESS, &pobj);
    if (status != PX_SUCCESS)
        return status;
    struct thread *nt = thread_new_user(ip, sp, arg, (struct process *)pobj);
    kobject_put(pobj);                          
    if (!nt)
        return PX_UNSUCCESSFUL;
    return publish_thread(nt, thread_handle);
}
int32_t syscall_new_thread_given_context(int64_t process_handle, int64_t *thread_handle,
                                         const void *context)
{
    if (!thread_handle)
        return PX_BUFFER_TOO_SMALL;
    if (!context || !virt_user_range_ok(context, sizeof(struct px_context), false) ||
        !virt_user_range_ok(thread_handle, sizeof(*thread_handle), true))
        return PX_INVALID_RANGE;
    if (!sched_current_thread())
        return PX_UNSUCCESSFUL;
    struct px_context uctx;
    memcpy(&uctx, context, sizeof(uctx));
    struct kobject *pobj;
    int32_t status = handle_get_object_as(process_handle, KOBJ_PROCESS, &pobj);
    if (status != PX_SUCCESS)
        return status;
    struct thread *nt = thread_new_user(0, 0, 0, (struct process *)pobj);
    kobject_put(pobj);
    if (!nt)
        return PX_UNSUCCESSFUL;
    status = context_from_user(&nt->context, &uctx);
    if (status != PX_SUCCESS) {
        thread_set_state(nt, THREAD_TERMINATED);
        kobject_put(&nt->obj);
        return status;
    }
    return publish_thread(nt, thread_handle);
}
int32_t syscall_terminate_thread(void)
{
    struct thread *cur = sched_current_thread();
    if (!cur)
        return PX_UNSUCCESSFUL;
    thread_terminate(cur);                      
    return PX_SUCCESS;
}
int32_t syscall_set_thread_context(int64_t thread_handle, const void *context)
{
    if (!context || !virt_user_range_ok(context, sizeof(struct px_context), false))
        return PX_INVALID_RANGE;
    struct px_context uctx;
    memcpy(&uctx, context, sizeof(uctx));
    struct kobject *obj;
    int32_t status = handle_get_object_as(thread_handle, KOBJ_THREAD, &obj);
    if (status != PX_SUCCESS)
        return status;
    struct thread *t = (struct thread *)obj;
    struct intr_frame fresh;
    status = context_from_user(&fresh, &uctx);
    if (status == PX_SUCCESS) {
        t->context = fresh;
        if (t == sched_current_thread()) {
            __atomic_store_n(&t->ctx_dirty, 1, __ATOMIC_RELEASE);
            yield_execution();
        }
    }
    kobject_put(obj);
    return status;
}
int32_t syscall_get_thread_context(int64_t thread_handle, void *context)
{
    if (!context || !virt_user_range_ok(context, sizeof(struct px_context), true))
        return PX_INVALID_RANGE;
    struct kobject *obj;
    int32_t status = handle_get_object_as(thread_handle, KOBJ_THREAD, &obj);
    if (status != PX_SUCCESS)
        return status;
    struct px_context uctx;
    context_to_user(&((struct thread *)obj)->context, &uctx);
    memcpy(context, &uctx, sizeof(uctx));
    kobject_put(obj);
    return PX_SUCCESS;
}
