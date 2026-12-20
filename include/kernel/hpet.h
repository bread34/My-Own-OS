#ifndef KERNEL_HPET_H
#define KERNEL_HPET_H
#include <kernel/types.h>
int      hpet_init(void);
bool     hpet_present(void);
uint64_t hpet_ticks(void);
uint64_t hpet_ns(void);                  
void     hpet_delay_us(uint64_t us);
#endif 
