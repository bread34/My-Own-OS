#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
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
#define KOBJ_MUTEX             4
#define WAIT_TIMEOUT_INFINITE  UINT64_MAX
extern void kobject_init(struct kobject *o, uint32_t type, const struct kobject_ops *ops);
extern void *kzalloc(size_t size);
extern void kfree(void *ptr);
extern int32_t wait_on_single_object(struct kobject *object, uint64_t timeout);
struct kmutex {
    struct kobject obj;
    volatile uint32_t locked;
};
static bool kmutex_test(struct kobject *obj)
{
    struct kmutex *m = (struct kmutex *)obj;
    uint32_t expected = 0;
    return __atomic_compare_exchange_n(&m->locked, &expected, 1, false,
                                       __ATOMIC_ACQUIRE, __ATOMIC_RELAXED);
}
static void kmutex_heap_destroy(struct kobject *obj)
{
    kfree(obj);
}
static const struct kobject_ops kmutex_heap_ops = { kmutex_heap_destroy, kmutex_test };
static const struct kobject_ops kmutex_static_ops = { NULL, kmutex_test };
void kmutex_init(struct kmutex *m)
{
    kobject_init(&m->obj, KOBJ_MUTEX, &kmutex_static_ops);
    __atomic_store_n(&m->locked, 0, __ATOMIC_RELEASE);
}
struct kmutex *kmutex_new(void)
{
    struct kmutex *m = kzalloc(sizeof(*m));
    if (!m)
        return NULL;
    kobject_init(&m->obj, KOBJ_MUTEX, &kmutex_heap_ops);
    return m;
}
void kmutex_lock(struct kmutex *m)
{
    if (kmutex_test(&m->obj))
        return;
    wait_on_single_object(&m->obj, WAIT_TIMEOUT_INFINITE);
}
bool kmutex_trylock(struct kmutex *m)
{
    return kmutex_test(&m->obj);
}
void kmutex_unlock(struct kmutex *m)
{
    __atomic_store_n(&m->locked, 0, __ATOMIC_RELEASE);
}
bool kmutex_is_locked(const struct kmutex *m)
{
    return __atomic_load_n(&m->locked, __ATOMIC_RELAXED) != 0;
}
