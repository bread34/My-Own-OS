#ifndef KERNEL_OBJECT_H
#define KERNEL_OBJECT_H
#include <kernel/types.h>
#define KOBJ_EVENT    1
#define KOBJ_THREAD   2
#define KOBJ_PROCESS  3
#define KOBJ_MUTEX    4
#define KOBJ_VMB      5
#define KOBJ_CHANNEL  6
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
void            kobject_init(struct kobject *o, uint32_t type, const struct kobject_ops *ops);
struct kobject *kobject_get(struct kobject *o);
void            kobject_put(struct kobject *o);
uint32_t        kobject_type(const struct kobject *o);
const char     *kobject_type_name(uint32_t type);
struct kobject *kobject_cast(struct kobject *o, uint32_t type);
bool            kobject_is_dispatcher(const struct kobject *o);
bool            kobject_test(struct kobject *o);       
#endif 
