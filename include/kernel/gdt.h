#ifndef KERNEL_GDT_H
#define KERNEL_GDT_H
#include <kernel/types.h>
#define SEL_KERNEL_CODE  0x08
#define SEL_KERNEL_DATA  0x10
#define SEL_USER_DATA    (0x20 | 3)
#define SEL_USER_CODE    (0x28 | 3)
#define SEL_TSS          0x30
void gdt_init(uint32_t cpu);
void gdt_set_rsp0(uint32_t cpu, uint64_t rsp0);   
#endif 
