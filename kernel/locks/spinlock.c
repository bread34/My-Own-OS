#include <stdbool.h>
#include <stdint.h>
extern uint64_t irq_save(void);
extern void irq_restore(uint64_t flags);
struct spinlock {
    volatile uint32_t locked;
};
void spinlock_init(struct spinlock *l)
{
    __atomic_store_n(&l->locked, 0, __ATOMIC_RELEASE);
}
uint64_t spinlock_lock(struct spinlock *l)
{
    uint64_t flags = irq_save();
    for (;;) {
        uint32_t expected = 0;
        if (__atomic_compare_exchange_n(&l->locked, &expected, 1, true,
                                        __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
            break;
        while (__atomic_load_n(&l->locked, __ATOMIC_RELAXED))
            __builtin_ia32_pause();
    }
    return flags;
}
bool spinlock_trylock(struct spinlock *l, uint64_t *flags)
{
    uint64_t saved = irq_save();
    uint32_t expected = 0;
    if (__atomic_compare_exchange_n(&l->locked, &expected, 1, false,
                                    __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) {
        *flags = saved;
        return true;
    }
    irq_restore(saved);
    return false;
}
void spinlock_unlock(struct spinlock *l, uint64_t flags)
{
    __atomic_store_n(&l->locked, 0, __ATOMIC_RELEASE);
    irq_restore(flags);
}
bool spinlock_is_locked(const struct spinlock *l)
{
    return __atomic_load_n(&l->locked, __ATOMIC_RELAXED) != 0;
}
