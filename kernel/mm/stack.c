#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
extern uint64_t pmm_alloc(uint32_t usage);
extern void pmm_free(uint64_t phys);
extern int32_t virt_kernel_map_data(uint64_t va, uint64_t pa);
extern uint64_t virt_kernel_unmap(uint64_t va);
#define PAGE_SIZE                 4096ULL
#define STACK_SIZE                (PAGE_SIZE * 16)
#define STACK_ALLOCATIONS_START   0xFFFFFC8000000000ULL
#define PAGE_USAGE_KERNEL_STACK   4
struct kernel_stack {
    uint64_t base;      
    uint64_t size;
};
static uint64_t stack_alloc_ptr = STACK_ALLOCATIONS_START;
bool kstack_alloc(struct kernel_stack *s)
{
    uint64_t base = __atomic_fetch_add(&stack_alloc_ptr, STACK_SIZE + PAGE_SIZE, __ATOMIC_RELAXED)
                    + PAGE_SIZE;                      
    for (uint64_t off = 0; off < STACK_SIZE; off += PAGE_SIZE) {
        uint64_t pa = pmm_alloc(PAGE_USAGE_KERNEL_STACK);
        if (!pa || virt_kernel_map_data(base + off, pa) != 0) {
            if (pa)
                pmm_free(pa);
            while (off > 0) {                         
                off -= PAGE_SIZE;
                pmm_free(virt_kernel_unmap(base + off));
            }
            return false;
        }
    }
    s->base = base;
    s->size = STACK_SIZE;
    return true;
}
uint64_t kstack_top(const struct kernel_stack *s)
{
    return s->base + s->size;
}
void kstack_free(struct kernel_stack *s)
{
    if (!s->base)
        return;
    for (uint64_t off = 0; off < s->size; off += PAGE_SIZE) {
        uint64_t pa = virt_kernel_unmap(s->base + off);
        if (pa)
            pmm_free(pa);
    }
    s->base = 0;
    s->size = 0;
}
