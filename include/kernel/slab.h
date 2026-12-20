#ifndef KERNEL_SLAB_H
#define KERNEL_SLAB_H
#include <kernel/types.h>
void   slab_init(void);
void  *kmalloc(size_t size);
void  *kzalloc(size_t size);
void   kfree(void *ptr);
size_t ksize(const void *ptr);
void  *krealloc(void *ptr, size_t size);
#endif 
