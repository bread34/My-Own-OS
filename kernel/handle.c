#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define PX_SUCCESS            0
#define PX_UNSUCCESSFUL      (-1)
#define PX_FAILED_TO_ALLOCATE (-3)
#define PX_NOT_FOUND         (-4)
#define PX_TYPE_MISMATCH     (-12)
#define PSEUDO_HANDLE_CURRENT_PROCESS  (-1)
#define PSEUDO_HANDLE_CURRENT_THREAD   (-2)
#define HANDLE_FIRST_ID  4
#define HANDLE_STEP      4
struct kobject;
struct process;
struct thread;
struct spinlock {
    volatile uint32_t locked;
};
extern uint64_t spinlock_lock(struct spinlock *l);
extern void spinlock_unlock(struct spinlock *l, uint64_t flags);
extern struct kobject *kobject_get(struct kobject *o);
extern void kobject_put(struct kobject *o);
extern uint32_t kobject_type(const struct kobject *o);
extern void *kzalloc(size_t size);
extern void *krealloc(void *ptr, size_t size);
extern void kfree(void *ptr);
extern void *memmove(void *dst, const void *src, size_t n);
extern struct thread *sched_current_thread(void);
extern struct process *thread_process(const struct thread *t);
struct handle_table;
extern struct handle_table *process_handle_table(struct process *p);
struct handle_entry {
    int64_t id;
    struct kobject *obj;
};
struct handle_table {
    struct spinlock lock;
    struct handle_entry *entries;       
    size_t count;
    size_t cap;
    int64_t next_id;
};
static long find_index(const struct handle_table *t, int64_t id)
{
    size_t lo = 0, hi = t->count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (t->entries[mid].id == id)
            return (long)mid;
        if (t->entries[mid].id < id)
            lo = mid + 1;
        else
            hi = mid;
    }
    return -1;
}
static bool insert_locked(struct handle_table *t, int64_t id, struct kobject *obj)
{
    if (t->count == t->cap) {
        size_t ncap = t->cap ? t->cap * 2 : 8;
        struct handle_entry *n = krealloc(t->entries, ncap * sizeof(*n));
        if (!n)
            return false;
        t->entries = n;
        t->cap = ncap;
    }
    size_t pos = t->count;
    if (t->count > 0 && t->entries[t->count - 1].id >= id) {
        size_t lo = 0, hi = t->count;
        while (lo < hi) {                               
            size_t mid = lo + (hi - lo) / 2;
            if (t->entries[mid].id < id)
                lo = mid + 1;
            else
                hi = mid;
        }
        if (lo < t->count && t->entries[lo].id == id)
            return false;                               
        pos = lo;
        memmove(&t->entries[pos + 1], &t->entries[pos], (t->count - pos) * sizeof(*t->entries));
    }
    t->entries[pos].id = id;
    t->entries[pos].obj = obj;
    t->count++;
    return true;
}
struct handle_table *handle_table_new(void)
{
    struct handle_table *t = kzalloc(sizeof(*t));
    if (t)
        t->next_id = HANDLE_FIRST_ID;
    return t;
}
void handle_table_free(struct handle_table *t)
{
    if (!t)
        return;
    for (size_t i = 0; i < t->count; i++)
        kobject_put(t->entries[i].obj);
    kfree(t->entries);
    kfree(t);
}
void handle_table_clear(struct handle_table *t)
{
    uint64_t flags = spinlock_lock(&t->lock);
    struct handle_entry *entries = t->entries;
    size_t count = t->count;
    t->entries = NULL;
    t->count = 0;
    t->cap = 0;
    spinlock_unlock(&t->lock, flags);
    for (size_t i = 0; i < count; i++)
        kobject_put(entries[i].obj);
    kfree(entries);
}
int64_t handle_table_insert(struct handle_table *t, struct kobject *obj)
{
    uint64_t flags = spinlock_lock(&t->lock);
    int64_t id = t->next_id;
    if (!insert_locked(t, id, obj)) {
        spinlock_unlock(&t->lock, flags);
        return 0;
    }
    t->next_id += HANDLE_STEP;
    spinlock_unlock(&t->lock, flags);
    return id;
}
struct kobject *handle_table_get(struct handle_table *t, int64_t id)
{
    struct kobject *obj = NULL;
    uint64_t flags = spinlock_lock(&t->lock);
    long idx = find_index(t, id);
    if (idx >= 0)
        obj = kobject_get(t->entries[idx].obj);
    spinlock_unlock(&t->lock, flags);
    return obj;
}
struct kobject *handle_table_remove(struct handle_table *t, int64_t id)
{
    struct kobject *obj = NULL;
    uint64_t flags = spinlock_lock(&t->lock);
    long idx = find_index(t, id);
    if (idx >= 0) {
        obj = t->entries[idx].obj;
        memmove(&t->entries[idx], &t->entries[idx + 1],
                (t->count - (size_t)idx - 1) * sizeof(*t->entries));
        t->count--;
    }
    spinlock_unlock(&t->lock, flags);
    return obj;
}
int32_t handle_clone_all(struct handle_table *from, struct handle_table *to)
{
    if (from == to)
        return PX_SUCCESS;
    struct handle_table *a = from < to ? from : to;
    struct handle_table *b = from < to ? to : from;
    uint64_t fa = spinlock_lock(&a->lock);
    uint64_t fb = spinlock_lock(&b->lock);
    int32_t status = PX_SUCCESS;
    for (size_t i = 0; i < from->count; i++) {
        struct kobject *ref = kobject_get(from->entries[i].obj);
        if (!insert_locked(to, from->entries[i].id, ref)) {
            kobject_put(ref);                   
            if (find_index(to, from->entries[i].id) < 0)
                status = PX_FAILED_TO_ALLOCATE;
        }
    }
    if (from->next_id > to->next_id)
        to->next_id = from->next_id;
    spinlock_unlock(&b->lock, fb);
    spinlock_unlock(&a->lock, fa);
    return status;
}
int32_t handle_get_object(int64_t id, struct kobject **out)
{
    struct thread *thread = sched_current_thread();
    if (!thread)
        return PX_UNSUCCESSFUL;             
    struct process *proc = thread_process(thread);
    if (id == PSEUDO_HANDLE_CURRENT_PROCESS) {
        *out = kobject_get((struct kobject *)proc);
        return PX_SUCCESS;
    }
    if (id == PSEUDO_HANDLE_CURRENT_THREAD) {
        *out = kobject_get((struct kobject *)thread);
        return PX_SUCCESS;
    }
    struct kobject *obj = handle_table_get(process_handle_table(proc), id);
    if (!obj)
        return PX_NOT_FOUND;
    *out = obj;
    return PX_SUCCESS;
}
int32_t handle_get_object_as(int64_t id, uint32_t type, struct kobject **out)
{
    struct kobject *obj;
    int32_t status = handle_get_object(id, &obj);
    if (status != PX_SUCCESS)
        return status;
    if (kobject_type(obj) != type) {
        kobject_put(obj);
        return PX_TYPE_MISMATCH;
    }
    *out = obj;
    return PX_SUCCESS;
}
int32_t handle_close(int64_t id)
{
    if (id == PSEUDO_HANDLE_CURRENT_PROCESS || id == PSEUDO_HANDLE_CURRENT_THREAD)
        return PX_UNSUCCESSFUL;
    struct thread *thread = sched_current_thread();
    if (!thread)
        return PX_UNSUCCESSFUL;
    struct kobject *obj = handle_table_remove(process_handle_table(thread_process(thread)), id);
    if (!obj)
        return PX_NOT_FOUND;
    kobject_put(obj);
    return PX_SUCCESS;
}
int32_t syscall_close(int64_t handle_id)
{
    return handle_close(handle_id);
}
