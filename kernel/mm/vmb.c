#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define PX_SUCCESS             0
#define PX_INVALID_RANGE      (-2)
#define PX_FAILED_TO_ALLOCATE (-3)
#define PX_INVALID_ARGUMENTS  (-6)
#define PX_NOT_SUPPORTED      (-7)
#define PX_BUFFER_TOO_SMALL   (-11)
#define PX_UNSUCCESSFUL       (-1)
#define KOBJ_VMB            5
#define PAGE_SIZE           4096ULL
#define PAGE_SHIFT          12
#define PAGE_USAGE_ANON     5
#define LEAF_ENTRIES        256
#define VMB_MAX_SIZE        (1ULL << 40)
#define VMB_BACKING_ANON    0
#define VMB_BACKING_PAGER   1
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
struct process;
struct thread;
struct handle_table;
extern uint64_t spinlock_lock(struct spinlock *l);
extern void spinlock_unlock(struct spinlock *l, uint64_t flags);
extern void kobject_init(struct kobject *o, uint32_t type, const struct kobject_ops *ops);
extern void kobject_put(struct kobject *o);
extern void *kzalloc(size_t size);
extern void kfree(void *ptr);
extern uint64_t pmm_alloc_zeroed(uint32_t usage);
extern void pmm_ref(uint64_t phys);
extern void pmm_free(uint64_t phys);
extern struct thread *sched_current_thread(void);
extern struct process *thread_process(const struct thread *t);
extern struct handle_table *process_handle_table(struct process *p);
extern int64_t handle_table_insert(struct handle_table *t, struct kobject *obj);
extern bool virt_user_range_ok(const void *ptr, size_t len, bool write);
struct vmb {
    struct kobject obj;
    size_t size;                        
    uint32_t backing;
    struct spinlock lock;
    uint64_t **dir;                     
    size_t dir_len;
};
static inline size_t align_up(size_t x, size_t a) { return (x + a - 1) & ~(a - 1); }
int32_t vmb_get_page(struct vmb *v, uint64_t off, uint64_t *phys);
static uint64_t *slot_for(struct vmb *v, uint64_t index, bool create)
{
    size_t d = (size_t)(index / LEAF_ENTRIES);
    if (d >= v->dir_len)
        return NULL;
    if (!v->dir[d]) {
        if (!create)
            return NULL;
        v->dir[d] = kzalloc(LEAF_ENTRIES * sizeof(uint64_t));
        if (!v->dir[d])
            return NULL;
    }
    return &v->dir[d][index % LEAF_ENTRIES];
}
static void vmb_destroy(struct kobject *obj)
{
    struct vmb *v = (struct vmb *)obj;
    for (size_t d = 0; d < v->dir_len; d++) {
        uint64_t *leaf = v->dir[d];
        if (!leaf)
            continue;
        for (size_t i = 0; i < LEAF_ENTRIES; i++) {
            if (leaf[i])
                pmm_free(leaf[i]);          
        }
        kfree(leaf);
    }
    kfree(v->dir);
    kfree(v);
}
static const struct kobject_ops vmb_ops = { vmb_destroy, NULL };
struct vmb *vmb_new(size_t size, uint32_t backing)
{
    size_t aligned = align_up(size, PAGE_SIZE);
    struct vmb *v = kzalloc(sizeof(*v));
    if (!v)
        return NULL;
    v->size = aligned;
    v->backing = backing;
    v->dir_len = ((aligned >> PAGE_SHIFT) + LEAF_ENTRIES - 1) / LEAF_ENTRIES;
    if (v->dir_len) {
        v->dir = kzalloc(v->dir_len * sizeof(uint64_t *));
        if (!v->dir) {
            kfree(v);
            return NULL;
        }
    }
    kobject_init(&v->obj, KOBJ_VMB, &vmb_ops);
    return v;
}
size_t vmb_size(const struct vmb *v)
{
    return v->size;
}
struct vmb *vmb_new_allocated_anon(size_t size)
{
    struct vmb *v = vmb_new(size, VMB_BACKING_ANON);
    if (!v)
        return NULL;
    for (uint64_t off = 0; off < v->size; off += PAGE_SIZE) {
        uint64_t phys;
        if (vmb_get_page(v, off, &phys) != PX_SUCCESS) {
            kobject_put(&v->obj);
            return NULL;
        }
        pmm_free(phys);                     
    }
    return v;
}
int32_t vmb_get_page(struct vmb *v, uint64_t off, uint64_t *phys)
{
    if (off >= v->size)                     
        return PX_INVALID_RANGE;
    uint64_t index = off >> PAGE_SHIFT;
    uint64_t flags = spinlock_lock(&v->lock);
    uint64_t *slot = slot_for(v, index, false);
    if (slot && *slot) {
        pmm_ref(*slot);
        *phys = *slot;
        spinlock_unlock(&v->lock, flags);
        return PX_SUCCESS;
    }
    if (v->backing == VMB_BACKING_PAGER) {
        spinlock_unlock(&v->lock, flags);
        return PX_NOT_SUPPORTED;            
    }
    slot = slot_for(v, index, true);
    uint64_t page = slot ? pmm_alloc_zeroed(PAGE_USAGE_ANON) : 0;
    if (!page) {
        spinlock_unlock(&v->lock, flags);
        return PX_FAILED_TO_ALLOCATE;
    }
    *slot = page;                           
    pmm_ref(page);                          
    *phys = page;
    spinlock_unlock(&v->lock, flags);
    return PX_SUCCESS;
}
int32_t vmb_backing_from_arg(uint64_t r, uint32_t *out)
{
    switch (r) {
    case 0:
        *out = VMB_BACKING_ANON;
        return PX_SUCCESS;
    case 1:
        *out = VMB_BACKING_PAGER;
        return PX_SUCCESS;
    default:
        return PX_INVALID_RANGE;
    }
}
int32_t syscall_new_vmb(int64_t *vmb_handle, size_t length, uint32_t backing)
{
    if (!vmb_handle)
        return PX_BUFFER_TOO_SMALL;
    if (!virt_user_range_ok(vmb_handle, sizeof(*vmb_handle), true))
        return PX_INVALID_RANGE;
    if (length == 0 || length > VMB_MAX_SIZE)
        return PX_INVALID_ARGUMENTS;
    struct thread *cur = sched_current_thread();
    if (!cur)
        return PX_UNSUCCESSFUL;
    struct vmb *v = vmb_new(length, backing);
    if (!v)
        return PX_FAILED_TO_ALLOCATE;
    int64_t handle = handle_table_insert(process_handle_table(thread_process(cur)), &v->obj);
    if (handle == 0) {
        kobject_put(&v->obj);
        return PX_FAILED_TO_ALLOCATE;
    }
    *vmb_handle = handle;
    return PX_SUCCESS;
}
