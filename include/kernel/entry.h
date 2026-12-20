#ifndef KERNEL_ENTRY_H
#define KERNEL_ENTRY_H
#include <kernel/types.h>
#include <kernel/mminit.h>
#define BOOT_MAGIC   0x50524C53u
#define MAX_E820     64
struct boot_info {
    uint32_t magic;                   
    uint32_t mmap_count;              
    uint32_t boot_drive;              
    uint32_t flags;                   
    struct e820_entry mmap[];
};
void     _start(const void *boot_info) NORETURN;          
void     arch_entry(const struct boot_info *bi) NORETURN; 
uint64_t arch_ticks(void);
void     init_thread(void *arg) NORETURN;                 
#endif 
