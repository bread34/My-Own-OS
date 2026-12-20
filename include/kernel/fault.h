#ifndef KERNEL_FAULT_H
#define KERNEL_FAULT_H
#include <kernel/types.h>
#define FAULT_READ   (1u << 0)
#define FAULT_WRITE  (1u << 1)
#define FAULT_EXEC   (1u << 2)
void    fault_init(void);                      
int32_t handle_fault(uint64_t addr, uint32_t type);
#endif 
