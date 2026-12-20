#ifndef KERNEL_MUTEX_H
#define KERNEL_MUTEX_H
#include <kernel/types.h>
#include <kernel/object.h>
struct kmutex {
    struct kobject obj;
    volatile uint32_t locked;
};
void          kmutex_init(struct kmutex *m);      
struct kmutex *kmutex_new(void);                  
void          kmutex_lock(struct kmutex *m);
bool          kmutex_trylock(struct kmutex *m);
void          kmutex_unlock(struct kmutex *m);
bool          kmutex_is_locked(const struct kmutex *m);
#endif 
