#ifndef KERNEL_PHYS_H
#define KERNEL_PHYS_H
#include <kernel/types.h>
#define PAGE_USAGE_RESERVED      0
#define PAGE_USAGE_FREE          1
#define PAGE_USAGE_TABLE         2
#define PAGE_USAGE_KERNEL_HEAP   3
#define PAGE_USAGE_KERNEL_STACK  4
#define PAGE_USAGE_ANON          5
void     phys_init(void);
uint64_t pmm_alloc(uint32_t usage);
uint64_t pmm_alloc_zeroed(uint32_t usage);
void     pmm_free(uint64_t phys);
void     pmm_ref(uint64_t phys);
uint32_t pmm_refcount(uint64_t phys);
uint32_t pmm_usage(uint64_t phys);
uint64_t pmm_total_pages(void);
uint64_t pmm_free_pages(void);
#endif 
