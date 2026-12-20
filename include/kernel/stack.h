#ifndef KERNEL_STACK_H
#define KERNEL_STACK_H
#include <kernel/types.h>
struct kernel_stack {
    uint64_t base;
    uint64_t size;
};
bool     kstack_alloc(struct kernel_stack *s);
uint64_t kstack_top(const struct kernel_stack *s);
void     kstack_free(struct kernel_stack *s);
#endif 
