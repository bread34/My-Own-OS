#ifndef KERNEL_MMINIT_H
#define KERNEL_MMINIT_H
#include <kernel/types.h>
struct e820_entry {
    uint64_t base;
    uint64_t length;
    uint32_t type;
    uint32_t acpi;
} PACKED;
#define E820_USABLE        1
#define E820_RESERVED      2
#define E820_ACPI_RECLAIM  3
#define E820_ACPI_NVS      4
#define E820_BAD           5
void     mminit_init(const struct e820_entry *map, uint32_t count);
void    *phys_to_virt(uint64_t pa);                 
uint64_t virt_to_phys(const void *va);
void    *mminit_map_phys(uint64_t pa, uint64_t len, int cacheable);
void     mminit_lowmap(int enable);                 
uint64_t mminit_kernel_pml4_phys(void);
uint64_t mminit_usable_bytes(void);
uint32_t mminit_region_count(void);
int      mminit_region(uint32_t i, uint64_t *base, uint64_t *length, uint32_t *type);
#endif 
