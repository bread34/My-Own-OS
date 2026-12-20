#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define PX_SUCCESS            0
#define PX_UNSUCCESSFUL      (-1)
#define PX_INVALID_RANGE     (-2)
#define PX_FAILED_TO_ALLOCATE (-3)
#define PX_ALREADY_EXISTS    (-5)
#define PX_INVALID_ARGUMENTS (-6)
#define PX_BUFFER_TOO_SMALL  (-11)
#define KOBJ_PROCESS  3
#define PSEUDO_HANDLE_CURRENT_PROCESS (-1)
#define PROCESS_NORMAL       0
#define PROCESS_TERMINATED   1
#define THREAD_TERMINATING   3
#define THREAD_TERMINATED    4
#define CLONE_COPY_ADDRESS_SPACE  (1u << 0)
#define CLONE_COPY_HANDLES        (1u << 1)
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
struct thread;
struct address_space;
struct handle_table;
extern void klog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
extern void kpanic(const char *fmt, ...) __attribute__((format(printf, 1, 2), noreturn));
extern uint64_t spinlock_lock(struct spinlock *l);
extern void spinlock_unlock(struct spinlock *l, uint64_t flags);
extern void kobject_init(struct kobject *o, uint32_t type, const struct kobject_ops *ops);
extern struct kobject *kobject_get(struct kobject *o);
extern void kobject_put(struct kobject *o);
extern void *kzalloc(size_t size);
extern void *krealloc(void *ptr, size_t size);
extern void kfree(void *ptr);
extern struct address_space *address_space_new(void);
extern void address_space_setup_for_user(struct address_space *as);
extern struct address_space *address_space_get(struct address_space *as);
extern void address_space_put(struct address_space *as);
extern struct address_space *kernel_address_space(void);
extern int32_t address_space_clone(struct address_space *to, struct address_space *from);
extern struct handle_table *handle_table_new(void);
extern void handle_table_free(struct handle_table *t);
extern void handle_table_clear(struct handle_table *t);
extern int64_t handle_table_insert(struct handle_table *t, struct kobject *obj);
extern int32_t handle_clone_all(struct handle_table *from, struct handle_table *to);
extern int32_t handle_get_object_as(int64_t id, uint32_t type, struct kobject **out);
extern struct thread *sched_current_thread(void);
extern struct process *thread_process(const struct thread *t);
extern uint32_t thread_get_state(struct thread *t);
extern void thread_set_state(struct thread *t, uint32_t state);
extern void thread_terminate(struct thread *t);
extern bool virt_user_range_ok(const void *ptr, size_t len, bool write);
struct process {
    struct kobject obj;
    uint64_t id;
    struct spinlock lock;               
    struct thread **threads;            
    size_t nthreads;
    size_t cap;
    volatile uint32_t state;
    struct handle_table *handles;
    struct address_space *as;           
    struct process *list_next;
    struct process *list_prev;
    bool in_list;
};
static struct spinlock list_lock;
static struct process *process_list;
static uint64_t next_process_id;
static struct process *kernel_proc;
static bool process_test(struct kobject *obj)
{
    return __atomic_load_n(&((struct process *)obj)->state, __ATOMIC_ACQUIRE) == PROCESS_TERMINATED;
}
static void process_destroy(struct kobject *obj)
{
    struct process *p = (struct process *)obj;
    address_space_put(p->as);
    handle_table_free(p->handles);
    kfree(p->threads);
    kfree(p);
}
static const struct kobject_ops process_ops = { process_destroy, process_test };
static struct process *process_alloc(struct address_space *as)
{
    struct process *p = kzalloc(sizeof(*p));
    if (!p)
        return NULL;
    p->handles = handle_table_new();
    if (!p->handles) {
        kfree(p);
        return NULL;
    }
    p->as = as;
    p->state = PROCESS_NORMAL;
    p->id = __atomic_fetch_add(&next_process_id, 1, __ATOMIC_RELAXED);
    kobject_init(&p->obj, KOBJ_PROCESS, &process_ops);
    kobject_get(&p->obj);
    uint64_t flags = spinlock_lock(&list_lock);
    p->list_next = process_list;
    if (process_list)
        process_list->list_prev = p;
    process_list = p;
    p->in_list = true;
    spinlock_unlock(&list_lock, flags);
    return p;
}
struct process *process_new(void)
{
    struct address_space *as = address_space_new();
    if (!as)
        return NULL;
    address_space_setup_for_user(as);
    struct process *p = process_alloc(as);
    if (!p)
        address_space_put(as);
    return p;
}
struct process *process_new_given_address_space(struct address_space *as)
{
    return process_alloc(address_space_get(as));
}
void process_init(void)
{
    kernel_proc = process_new_given_address_space(kernel_address_space());
    if (!kernel_proc)
        kpanic("process_init: cannot create the kernel process");
    klog("process: kernel process is #%lu\n", kernel_proc->id);
}
struct process *process_kernel(void)
{
    return kernel_proc;
}
uint64_t process_id(const struct process *p)
{
    return p->id;
}
struct address_space *process_address_space(struct process *p)
{
    return p->as;
}
struct handle_table *process_handle_table(struct process *p)
{
    return p->handles;
}
bool process_is_terminated(const struct process *p)
{
    return __atomic_load_n(&p->state, __ATOMIC_ACQUIRE) == PROCESS_TERMINATED;
}
void process_add_thread(struct process *p, struct thread *t)
{
    uint64_t flags = spinlock_lock(&p->lock);
    if (p->nthreads == p->cap) {
        size_t ncap = p->cap ? p->cap * 2 : 4;
        struct thread **n = krealloc(p->threads, ncap * sizeof(*n));
        if (!n)
            kpanic("process_add_thread: out of memory");
        p->threads = n;
        p->cap = ncap;
    }
    p->threads[p->nthreads++] = t;
    spinlock_unlock(&p->lock, flags);
}
void process_remove_thread(struct process *p, struct thread *t)
{
    uint64_t flags = spinlock_lock(&p->lock);
    for (size_t i = 0; i < p->nthreads; i++) {
        if (p->threads[i] == t) {
            p->threads[i] = p->threads[--p->nthreads];      
            break;
        }
    }
    spinlock_unlock(&p->lock, flags);
}
void process_terminate(struct process *p)
{
    uint64_t flags = spinlock_lock(&p->lock);
    for (size_t i = 0; i < p->nthreads; i++) {
        if (thread_get_state(p->threads[i]) != THREAD_TERMINATED)
            thread_set_state(p->threads[i], THREAD_TERMINATING);
    }
    __atomic_store_n(&p->state, PROCESS_TERMINATED, __ATOMIC_RELEASE);
    spinlock_unlock(&p->lock, flags);
    handle_table_clear(p->handles);
    bool was_listed = false;
    flags = spinlock_lock(&list_lock);
    if (p->in_list) {
        if (p->list_prev)
            p->list_prev->list_next = p->list_next;
        else
            process_list = p->list_next;
        if (p->list_next)
            p->list_next->list_prev = p->list_prev;
        p->list_next = NULL;
        p->list_prev = NULL;
        p->in_list = false;
        was_listed = true;
    }
    spinlock_unlock(&list_lock, flags);
    if (was_listed)
        kobject_put(&p->obj);           
}
int32_t syscall_new_process(int64_t *process_handle)
{
    if (!process_handle)
        return PX_BUFFER_TOO_SMALL;
    if (!virt_user_range_ok(process_handle, sizeof(*process_handle), true))
        return PX_INVALID_RANGE;
    struct thread *cur = sched_current_thread();
    if (!cur)
        return PX_UNSUCCESSFUL;
    struct process *np = process_new();
    if (!np)
        return PX_FAILED_TO_ALLOCATE;
    int64_t h = handle_table_insert(thread_process(cur)->handles, &np->obj);
    if (h == 0) {
        process_terminate(np);          
        kobject_put(&np->obj);
        return PX_FAILED_TO_ALLOCATE;
    }
    *process_handle = h;
    return PX_SUCCESS;
}
int32_t syscall_terminate_process(int64_t process_handle)
{
    struct kobject *obj;
    int32_t status = handle_get_object_as(process_handle, KOBJ_PROCESS, &obj);
    if (status != PX_SUCCESS)
        return status;
    struct process *p = (struct process *)obj;
    if (p == kernel_proc) {
        kobject_put(obj);
        return PX_INVALID_ARGUMENTS;
    }
    process_terminate(p);
    if (process_handle == PSEUDO_HANDLE_CURRENT_PROCESS) {
        struct thread *cur = sched_current_thread();
        kobject_put(obj);               
        thread_terminate(cur);          
        return PX_SUCCESS;
    }
    kobject_put(obj);
    return PX_SUCCESS;
}
int32_t process_clone_flags_from_arg(uint64_t r, uint32_t *out)
{
    if (r > 0x7FFFFFFFULL)
        return PX_INVALID_ARGUMENTS;
    if ((uint32_t)r & ~(CLONE_COPY_ADDRESS_SPACE | CLONE_COPY_HANDLES))
        return PX_INVALID_ARGUMENTS;
    *out = (uint32_t)r;
    return PX_SUCCESS;
}
int32_t syscall_clone(int64_t process_handle_from, int64_t process_handle_to, uint32_t flags)
{
    struct thread *cur = sched_current_thread();
    if (!cur)
        return PX_UNSUCCESSFUL;
    struct process *running_proc = thread_process(cur);
    struct kobject *from_obj;
    struct kobject *to_obj;
    int32_t status = handle_get_object_as(process_handle_from, KOBJ_PROCESS, &from_obj);
    if (status != PX_SUCCESS)
        return status;
    status = handle_get_object_as(process_handle_to, KOBJ_PROCESS, &to_obj);
    if (status != PX_SUCCESS) {
        kobject_put(from_obj);
        return status;
    }
    struct process *from = (struct process *)from_obj;
    struct process *to = (struct process *)to_obj;
    if (from == to) {
        status = PX_ALREADY_EXISTS;
    } else if (to == running_proc) {
        status = PX_INVALID_ARGUMENTS;
    } else {
        status = PX_SUCCESS;
        if (flags & CLONE_COPY_ADDRESS_SPACE)
            status = address_space_clone(to->as, from->as);
        if (status == PX_SUCCESS && (flags & CLONE_COPY_HANDLES))
            status = handle_clone_all(from->handles, to->handles);
    }
    kobject_put(to_obj);
    kobject_put(from_obj);
    return status;
}
