#ifndef KERNEL_SMP_H
#define KERNEL_SMP_H
#include <kernel/types.h>
struct percpu {
    uint64_t self;               
    uint64_t kernel_rsp;         
    uint64_t user_rsp;           
    uint32_t cpu_index;          
    uint32_t apic_id;            
    uint64_t current_thread;     
    uint64_t reserved[3];        
};
_Static_assert(offsetof(struct percpu, kernel_rsp) == 8, "syscall_entry.asm depends on this");
_Static_assert(offsetof(struct percpu, user_rsp) == 16, "syscall_entry.asm depends on this");
_Static_assert(offsetof(struct percpu, cpu_index) == 24, "smp_current_cpu() depends on this");
_Static_assert(offsetof(struct percpu, current_thread) == 32, "the scheduler depends on this");
void           smp_init_bsp(void);
void           smp_start_aps(void);
void           ap_entry(uint64_t cpu_index);
uint32_t       smp_current_cpu(void);
uint32_t       smp_cpu_count(void);
struct percpu *this_cpu(void);
#endif 
