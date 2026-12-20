#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
extern void kpanic(const char *fmt, ...) __attribute__((format(printf, 1, 2), noreturn));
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
#define KOBJ_EVENT    1
#define KOBJ_THREAD   2
#define KOBJ_PROCESS  3
#define KOBJ_MUTEX    4
#define KOBJ_VMB      5
#define KOBJ_CHANNEL  6
void kobject_init(struct kobject *o, uint32_t type, const struct kobject_ops *ops)
{
    o->type = type;
    o->ops = ops;
    __atomic_store_n(&o->refcount, 1, __ATOMIC_RELEASE);
}
struct kobject *kobject_get(struct kobject *o)
{
    if (o)
        __atomic_add_fetch(&o->refcount, 1, __ATOMIC_ACQ_REL);
    return o;
}
const char *kobject_type_name(uint32_t type)
{
    switch (type) {
    case KOBJ_EVENT:   return "event";
    case KOBJ_THREAD:  return "thread";
    case KOBJ_PROCESS: return "process";
    case KOBJ_MUTEX:   return "mutex";
    case KOBJ_VMB:     return "vmb";
    case KOBJ_CHANNEL: return "channel";
    default:           return "unknown";
    }
}
void kobject_put(struct kobject *o)
{
    if (!o)
        return;
    uint32_t prev = __atomic_fetch_sub(&o->refcount, 1, __ATOMIC_ACQ_REL);
    if (prev == 0)
        kpanic("kobject_put: refcount underflow on a %s object", kobject_type_name(o->type));
    if (prev == 1 && o->ops && o->ops->destroy)
        o->ops->destroy(o);
}
uint32_t kobject_type(const struct kobject *o)
{
    return o->type;
}
struct kobject *kobject_cast(struct kobject *o, uint32_t type)
{
    return (o && o->type == type) ? o : NULL;
}
bool kobject_is_dispatcher(const struct kobject *o)
{
    return o && o->ops && o->ops->test;
}
bool kobject_test(struct kobject *o)
{
    return kobject_is_dispatcher(o) && o->ops->test(o);
}
