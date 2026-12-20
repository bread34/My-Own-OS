#ifndef KERNEL_SPINLOCK_H
#define KERNEL_SPINLOCK_H
#include <kernel/types.h>
struct spinlock {
    volatile uint32_t locked;
};
#define SPINLOCK_INIT { 0 }
void     spinlock_init(struct spinlock *l);
uint64_t spinlock_lock(struct spinlock *l);
bool     spinlock_trylock(struct spinlock *l, uint64_t *flags);
void     spinlock_unlock(struct spinlock *l, uint64_t flags);
bool     spinlock_is_locked(const struct spinlock *l);
#endif 
